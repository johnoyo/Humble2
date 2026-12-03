#include "SlangReflectionUtils.h"

#include "JobSystem.h"
#include "Resources/ResourceManager.h"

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

                JobContext shaderTextureCtx;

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
                                .debugName = "shader-uniform-buffer",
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

                            AssetManager::Instance->GetAssetAsync<Texture>(textureMapUUID, &shaderTextureCtx);
                            textureUUIDs.push_back(textureMapUUID);
                        }
                    }
                }

                AssetManager::Instance->WaitForAsyncJobs(&shaderTextureCtx);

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
                    .debugName = "shader-bind-group",
                    .layout = reflectionData.GetBindGroupLayout(descriptorSet.set),
                    .textures = textureBindings,
                    .buffers = bufferBindings,
                }));
            }

            return bindGroups;
        }
    }
}
