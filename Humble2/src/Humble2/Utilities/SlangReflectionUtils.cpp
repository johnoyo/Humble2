#include "SlangReflectionUtils.h"

#include "Resources/ResourceManager.h"
#include "Utilities/TextureUtilities.h"

namespace HBL2
{
    namespace ShaderReflect
    {
        static bool ShouldSkipSet(uint32_t descriptorSet, Span<const uint32_t> sets)
        {
            for (const auto& set : sets)
            {
                if (descriptorSet == set)
                {
                    return false;
                }
            }

            return true;
        }

        StaticDArray<Handle<BindGroup>, 4> GetBindGroupsFromYAML(const ShaderReflectionData& reflectionData, const YAML::Node& properties, Span<const uint32_t> sets)
        {
            StaticDArray<Handle<BindGroup>, 4> bindGroups;

            for (const auto& descriptorSet : reflectionData.descriptorSets)
            {
                if (ShouldSkipSet(descriptorSet.set, sets))
                {
                    continue;
                }

                JobContext textureCtx;

                StaticDArray<UUID, 8> textureUUIDs;
                StaticDArray<BindGroupDescriptor::TextureEntry, 8> textureBindings;
                StaticDArray<BindGroupDescriptor::BufferEntry, 8> bufferBindings;

                for (const auto& b : descriptorSet.bindings)
                {
                    if (b.type == ShaderResourceType::UniformBuffer || b.type == ShaderResourceType::UniformBufferDynamicOffset)
                    {
                        std::vector<uint8_t> uniformBufferBytes(b.size);

                        const auto bufferProp = properties[b.name];

                        if (bufferProp.IsDefined())
                        {
                            for (const auto& m : b.members)
                            {
                                const auto& memberProp = bufferProp[m.name];

                                if (!memberProp.IsDefined())
                                {
                                    continue;
                                }

                                uint8_t* memberPtr = uniformBufferBytes.data() + m.offset;

                                switch (m.typeInfo.base)
                                {
                                case MemberBaseType::Float:
                                {
                                    if (m.typeInfo.isArray)
                                    {
                                        const uint32_t stride = m.typeInfo.arrayCount > 0 ? m.size / m.typeInfo.arrayCount : 0;

                                        for (uint32_t i = 0; i < m.typeInfo.arrayCount; ++i)
                                        {
                                            if (!memberProp[i].IsDefined())
                                            {
                                                continue;
                                            }

                                            float* f = reinterpret_cast<float*>(memberPtr + i * stride);

                                            if (m.typeInfo.cols == 1)
                                            {
                                                *f = memberProp[i].as<float>();
                                            }
                                            else if (m.typeInfo.cols == 2)
                                            {
                                                const glm::vec2& vec2 = memberProp[i].as<glm::vec2>();

                                                f[0] = vec2.x;
                                                f[1] = vec2.y;
                                            }
                                            else if (m.typeInfo.cols == 3)
                                            {
                                                const glm::vec3& vec3 = memberProp[i].as<glm::vec3>();

                                                f[0] = vec3.x;
                                                f[1] = vec3.y;
                                                f[2] = vec3.z;
                                            }
                                            else if (m.typeInfo.cols == 4)
                                            {
                                                const glm::vec4& vec4 = memberProp[i].as<glm::vec4>();

                                                f[0] = vec4.x;
                                                f[1] = vec4.y;
                                                f[2] = vec4.z;
                                                f[3] = vec4.w;
                                            }
                                        }
                                    }
                                    else
                                    {
                                        float* f = reinterpret_cast<float*>(memberPtr);

                                        if (m.typeInfo.cols == 1)
                                        {
                                            *f = memberProp.as<float>();
                                        }
                                        else if (m.typeInfo.cols == 2)
                                        {
                                            const glm::vec2& vec2 = memberProp.as<glm::vec2>();

                                            f[0] = vec2.x;
                                            f[1] = vec2.y;
                                        }
                                        else if (m.typeInfo.cols == 3)
                                        {
                                            const glm::vec3& vec3 = memberProp.as<glm::vec3>();

                                            f[0] = vec3.x;
                                            f[1] = vec3.y;
                                            f[2] = vec3.z;
                                        }
                                        else if (m.typeInfo.cols == 4)
                                        {
                                            const glm::vec4& vec4 = memberProp.as<glm::vec4>();

                                            f[0] = vec4.x;
                                            f[1] = vec4.y;
                                            f[2] = vec4.z;
                                            f[3] = vec4.w;
                                        }
                                    }
                                    break;
                                }
                                }
                            }

                            auto userBuffer = ResourceManager::Instance->CreateBuffer({
                                .debugName = "uniform-buffer",
                                .usage = BufferUsage::UNIFORM,
                                .memoryUsage = MemoryUsage::GPU_CPU,
                                .byteSize = (uint32_t)b.size,
                                .initialData = (void*)uniformBufferBytes.data(),
                            });

                            bufferBindings.push_back({ .buffer = userBuffer, });
                        }
                    }
                    else if (b.type == ShaderResourceType::SampledTexture || b.type == ShaderResourceType::CombinedTextureSampler || b.type == ShaderResourceType::StorageTexture)
                    {
                        const auto textureProp = properties[b.name];

                        if (textureProp.IsDefined())
                        {
                            UUID textureMapUUID = textureProp.as<UUID>();

                            AssetManager::Instance->GetAssetAsync<Texture>(textureMapUUID, &textureCtx);
                            textureUUIDs.push_back(textureMapUUID);
                        }
                    }
                }

                AssetManager::Instance->WaitForAsyncJobs(&textureCtx);

                for (auto uuid : textureUUIDs)
                {
                    // The assets are loaded now, so GetAsset will just grab the resource handle.
                    textureBindings.push_back({ AssetManager::Instance->GetAsset<Texture>(uuid) });
                }

                // If there is only one texture and is not set, use the built in white texture.
                if (textureBindings.size() == 1)
                {
                    if (!textureBindings[0].texture.IsValid())
                    {
                        textureBindings[0].texture = ResourceManager::Instance->WhiteTexture;
                    }
                }

                bindGroups.push_back(ResourceManager::Instance->CreateBindGroup({
                    .debugName = "bind-group",
                    .layout = reflectionData.GetBindGroupLayout(descriptorSet.set),
                    .textures = textureBindings,
                    .buffers = bufferBindings,
                }));
            }

            return bindGroups;
        }

        void PopulateBindGroupDataFromYAML(const ShaderReflectionData& reflectionData, const YAML::Node& properties, Span<const uint32_t> sets, StaticArray<std::vector<uint8_t>, 8>& uniformBufferData, StaticArray<uint32_t, 8>& uniformTextureData)
        {
            for (const auto& descriptorSet : reflectionData.descriptorSets)
            {
                if (ShouldSkipSet(descriptorSet.set, sets))
                {
                    continue;
                }

                uint32_t uniformBufferSize = 0;
                uint32_t uniformTextureSize = 0;

                for (const auto& b : descriptorSet.bindings)
                {
                    if (b.type == ShaderResourceType::UniformBuffer || b.type == ShaderResourceType::UniformBufferDynamicOffset)
                    {
                        auto& uniformBufferBytes = uniformBufferData[uniformBufferSize++];
                        uniformBufferBytes.resize(b.size);

                        const auto& bufferProp = properties[b.name];

                        if (bufferProp.IsDefined())
                        {
                            for (const auto& m : b.members)
                            {
                                const auto& memberProp = bufferProp[m.name];

                                if (!memberProp.IsDefined())
                                {
                                    continue;
                                }

                                uint8_t* memberPtr = uniformBufferBytes.data() + m.offset;

                                switch (m.typeInfo.base)
                                {
                                case MemberBaseType::Float:
                                {
                                    if (m.typeInfo.isArray)
                                    {
                                        const uint32_t stride = m.typeInfo.arrayCount > 0 ? m.size / m.typeInfo.arrayCount : 0;

                                        for (uint32_t i = 0; i < m.typeInfo.arrayCount; ++i)
                                        {
                                            if (!memberProp[i].IsDefined())
                                            {
                                                continue;
                                            }

                                            float* f = reinterpret_cast<float*>(memberPtr + i * stride);

                                            if (m.typeInfo.cols == 1)
                                            {
                                                *f = memberProp[i].as<float>();
                                            }
                                            else if (m.typeInfo.cols == 2)
                                            {
                                                const glm::vec2& vec2 = memberProp[i].as<glm::vec2>();

                                                f[0] = vec2.x;
                                                f[1] = vec2.y;
                                            }
                                            else if (m.typeInfo.cols == 3)
                                            {
                                                const glm::vec3& vec3 = memberProp[i].as<glm::vec3>();

                                                f[0] = vec3.x;
                                                f[1] = vec3.y;
                                                f[2] = vec3.z;
                                            }
                                            else if (m.typeInfo.cols == 4)
                                            {
                                                const glm::vec4& vec4 = memberProp[i].as<glm::vec4>();

                                                f[0] = vec4.x;
                                                f[1] = vec4.y;
                                                f[2] = vec4.z;
                                                f[3] = vec4.w;
                                            }
                                        }
                                    }
                                    else
                                    {
                                        float* f = reinterpret_cast<float*>(memberPtr);

                                        if (m.typeInfo.cols == 1)
                                        {
                                            *f = memberProp.as<float>();
                                        }
                                        else if (m.typeInfo.cols == 2)
                                        {
                                            const glm::vec2& vec2 = memberProp.as<glm::vec2>();

                                            f[0] = vec2.x;
                                            f[1] = vec2.y;
                                        }
                                        else if (m.typeInfo.cols == 3)
                                        {
                                            const glm::vec3& vec3 = memberProp.as<glm::vec3>();

                                            f[0] = vec3.x;
                                            f[1] = vec3.y;
                                            f[2] = vec3.z;
                                        }
                                        else if (m.typeInfo.cols == 4)
                                        {
                                            const glm::vec4& vec4 = memberProp.as<glm::vec4>();

                                            f[0] = vec4.x;
                                            f[1] = vec4.y;
                                            f[2] = vec4.z;
                                            f[3] = vec4.w;
                                        }
                                    }
                                    break;
                                }
                                }
                            }
                        }
                    }
                    else if (b.type == ShaderResourceType::SampledTexture || b.type == ShaderResourceType::CombinedTextureSampler || b.type == ShaderResourceType::StorageTexture)
                    {
                        const auto& textureProp = properties[b.name];

                        if (textureProp.IsDefined())
                        {
                            UUID textureMapUUID = textureProp.as<UUID>();

                            auto handle = AssetManager::Instance->GetAsset<Texture>(textureMapUUID);
                            auto assetHandle = AssetManager::Instance->GetHandleFromUUID(textureMapUUID);

                            uniformTextureData[uniformTextureSize++] = assetHandle.Pack();
                        }
                    }
                }
            }
        }
        void DrawBindGroupData(const ShaderReflectionData& reflectionData, Span<const uint32_t> sets, StaticArray<std::vector<uint8_t>, 8>& uniformBufferData, StaticArray<uint32_t, 8>& uniformTextureData, bool& needsReimport, bool& bindGroupNeedsReimport, JobContext& textureLoadingCtx, StaticFunction<void(uint32_t, std::vector<uint8_t>&), 128>&& onDirty)
        {
            for (const auto& descriptorSet : reflectionData.descriptorSets)
            {
                if (ShouldSkipSet(descriptorSet.set, sets))
                {
                    continue;
                }

                uint32_t uniformBufferSize = 0;
                uint32_t uniformTextureSize = 0;

                for (const auto& b : descriptorSet.bindings)
                {
                    if (b.type == ShaderResourceType::UniformBuffer || b.type == ShaderResourceType::UniformBufferDynamicOffset)
                    {
                        auto& uniformBufferBytes = uniformBufferData[uniformBufferSize];

                        ImGui::Text(b.name.c_str());

                        bool dirty = false;
                        uint32_t memberIndex = 0;

                        for (const auto& m : b.members)
                        {
                            uint8_t* memberPtr = uniformBufferBytes.data() + m.offset;
                            static std::vector<uint32_t> enableColorEdit(b.members.size(), 0);

                            switch (m.typeInfo.base)
                            {
                            case MemberBaseType::Float:
                            {
                                if (m.typeInfo.isArray)
                                {
                                    const uint32_t stride = m.typeInfo.arrayCount > 0 ? m.size / m.typeInfo.arrayCount : 0;

                                    for (uint32_t i = 0; i < m.typeInfo.arrayCount; ++i)
                                    {
                                        float* f = reinterpret_cast<float*>(memberPtr + i * stride);
                                        const std::string label = m.name + "[" + std::to_string(i) + "]";

                                        if (m.typeInfo.cols == 1)
                                        {
                                            dirty |= ImGui::InputFloat(label.c_str(), f, 0.f, 0.f, "%.5f");
                                        }
                                        else if (m.typeInfo.cols == 2)
                                        {
                                            dirty |= ImGui::InputFloat2(label.c_str(), f, "%.5f");
                                        }
                                        else if (m.typeInfo.cols == 3)
                                        {
                                            if (enableColorEdit[memberIndex])
                                            {
                                                dirty |= ImGui::ColorEdit3(label.c_str(), f, ImGuiColorEditFlags_DefaultOptions_);
                                            }
                                            else
                                            {
                                                dirty |= ImGui::InputFloat3(label.c_str(), f, "%.5f");
                                            }
                                            ImGui::SameLine();
                                            ImGui::Checkbox(std::string("##" + label).c_str(), (bool*)&enableColorEdit[memberIndex]);
                                            if (ImGui::BeginItemTooltip())
                                            {
                                                ImGui::Text("Enable / Disable color edit mode");
                                                ImGui::EndTooltip();
                                            }
                                        }
                                        else if (m.typeInfo.cols == 4)
                                        {
                                            if (enableColorEdit[memberIndex])
                                            {
                                                dirty |= ImGui::ColorEdit4(label.c_str(), f, ImGuiColorEditFlags_DefaultOptions_);
                                            }
                                            else
                                            {
                                                dirty |= ImGui::InputFloat4(label.c_str(), f, "%.5f");
                                            }
                                            ImGui::SameLine();
                                            ImGui::Checkbox(std::string("##" + label).c_str(), (bool*)&enableColorEdit[memberIndex]);
                                            if (ImGui::BeginItemTooltip())
                                            {
                                                ImGui::Text("Enable / Disable color edit mode");
                                                ImGui::EndTooltip();
                                            }
                                        }
                                    }
                                }
                                else
                                {
                                    float* f = reinterpret_cast<float*>(memberPtr);

                                    if (m.typeInfo.cols == 1)
                                    {
                                        dirty |= ImGui::InputFloat(m.name.c_str(), f, 0.f, 0.f, "%.5f");
                                    }
                                    else if (m.typeInfo.cols == 2)
                                    {
                                        dirty |= ImGui::InputFloat2(m.name.c_str(), f, "%.5f");
                                    }
                                    else if (m.typeInfo.cols == 3)
                                    {
                                        if (enableColorEdit[memberIndex])
                                        {
                                            dirty |= ImGui::ColorEdit3(m.name.c_str(), f, ImGuiColorEditFlags_DefaultOptions_);
                                        }
                                        else
                                        {
                                            dirty |= ImGui::InputFloat3(m.name.c_str(), f, "%.5f");
                                        }
                                        ImGui::SameLine();
                                        ImGui::Checkbox(std::string("##" + m.name).c_str(), (bool*)&enableColorEdit[memberIndex]);
                                        if (ImGui::BeginItemTooltip())
                                        {
                                            ImGui::Text("Enable / Disable color edit mode");
                                            ImGui::EndTooltip();
                                        }
                                    }
                                    else if (m.typeInfo.cols == 4)
                                    {
                                        if (enableColorEdit[memberIndex])
                                        {
                                            dirty |= ImGui::ColorEdit4(m.name.c_str(), f, ImGuiColorEditFlags_DefaultOptions_);
                                        }
                                        else
                                        {
                                            dirty |= ImGui::InputFloat4(m.name.c_str(), f, "%.5f");
                                        }
                                        ImGui::SameLine();
                                        ImGui::Checkbox(std::string("##" + m.name).c_str(), (bool*)&enableColorEdit[memberIndex]);
                                        if (ImGui::BeginItemTooltip())
                                        {
                                            ImGui::Text("Enable / Disable color edit mode");
                                            ImGui::EndTooltip();
                                        }
                                    }
                                }
                                break;
                            }
                            }

                            memberIndex++;
                        }

                        if (dirty)
                        {
                            onDirty(uniformBufferSize, uniformBufferBytes);
                            needsReimport = true;
                        }

                        uniformBufferSize++;
                    }
                    else if (b.type == ShaderResourceType::SampledTexture || b.type == ShaderResourceType::CombinedTextureSampler || b.type == ShaderResourceType::StorageTexture)
                    {
                        auto& userMapHandlePacked = uniformTextureData[uniformTextureSize++];

                        ImGui::InputScalar(b.name.c_str(), ImGuiDataType_U32, (void*)(intptr_t*)&userMapHandlePacked);

                        Handle<Asset> userMapAssetHandle = Handle<Asset>::UnPack(userMapHandlePacked);

                        if (!bindGroupNeedsReimport && !AssetManager::Instance->IsAssetLoaded(userMapAssetHandle))
                        {
                            AssetManager::Instance->GetAssetAsync<Texture>(userMapAssetHandle, &textureLoadingCtx);
                        }

                        if (ImGui::BeginDragDropTarget())
                        {
                            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("Content_Browser_Item_Texture"))
                            {
                                userMapHandlePacked = *((uint32_t*)payload->Data);
                                userMapAssetHandle = Handle<Asset>::UnPack(userMapHandlePacked);

                                if (userMapAssetHandle.IsValid())
                                {
                                    TextureUtilities::Get().CreateAssetMetadataFile(userMapAssetHandle);
                                }

                                AssetManager::Instance->GetAssetAsync<Texture>(userMapAssetHandle, &textureLoadingCtx);

                                bindGroupNeedsReimport = true;
                            }

                            ImGui::EndDragDropTarget();
                        }
                    }
                }
            }
        }
    }
}
