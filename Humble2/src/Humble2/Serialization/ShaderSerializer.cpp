#include "ShaderSerializer.h"

#include "Asset/EditorAssetManager.h"
#include "Utilities/YamlUtilities.h"
#include "Utilities/ShaderUtilities.h"

namespace HBL2
{
    // Yaml helpers in anonymous namespace.
    namespace
    {
        static bool VariantExists(const YAML::Node& existingVariants, uint64_t newVariantHash)
        {
            for (const auto& variant : existingVariants)
            {
                if (variant["Variant"].as<uint64_t>() == newVariantHash)
                {
                    return true;
                }
            }

            return false;
        }

        static YAML::Node VariantToYAMLNode(uint64_t newVariantHash, const ShaderDescriptor::RenderPipeline::PackedVariant& variant)
        {
            YAML::Node baseVariant;

            baseVariant["Variant"] = newVariantHash;

            baseVariant["RasterState"]["Topology"] = (int)variant.topology;
            baseVariant["RasterState"]["PolygonMode"] = (int)variant.polygonMode;
            baseVariant["RasterState"]["CullMode"] = (int)variant.cullMode;
            baseVariant["RasterState"]["FrontFace"] = (int)variant.frontFace;

            baseVariant["BlendState"]["Enabled"] = (bool)variant.blendEnabled;
            baseVariant["BlendState"]["ColorOutputEnabled"] = (bool)variant.colorOutput;

            baseVariant["DepthState"]["Enabled"] = (bool)variant.depthEnabled;
            baseVariant["DepthState"]["WriteEnabled"] = (bool)variant.depthWrite;
            baseVariant["DepthState"]["StencilEnabled"] = (bool)variant.stencilEnabled;
            baseVariant["DepthState"]["DepthTest"] = (int)variant.depthCompare;

            baseVariant["ShaderConstantsState"]["ShaderConstantBool0"] = (bool)variant.shaderConstantBool0;
            baseVariant["ShaderConstantsState"]["ShaderConstantBool1"] = (bool)variant.shaderConstantBool1;
            baseVariant["ShaderConstantsState"]["ShaderConstantBool2"] = (bool)variant.shaderConstantBool2;
            baseVariant["ShaderConstantsState"]["ShaderConstantBool3"] = (bool)variant.shaderConstantBool3;
            baseVariant["ShaderConstantsState"]["ShaderConstantBool4"] = (bool)variant.shaderConstantBool4;
            baseVariant["ShaderConstantsState"]["ShaderConstantBool5"] = (bool)variant.shaderConstantBool5;
            baseVariant["ShaderConstantsState"]["ShaderConstantBool6"] = (bool)variant.shaderConstantBool6;
            baseVariant["ShaderConstantsState"]["ShaderConstantBool7"] = (bool)variant.shaderConstantBool7;

            return baseVariant;
        }
    }

	ShaderSerializer::ShaderSerializer(Handle<Asset> shaderAsset)
		: m_Context(shaderAsset)
	{

	}

	void ShaderSerializer::SerializeWithDefaultMetadata(ShaderType shaderType)
	{
        Asset* asset = AssetManager::Instance->GetAssetMetadata(m_Context);

        const auto& filesystemPath = Project::GetAssetFileSystemPath(asset->FilePath);
        const auto& workingDirectory = Project::GetAssetDirectory().parent_path().parent_path();
        const auto& path = std::filesystem::exists(filesystemPath) ? filesystemPath : workingDirectory / asset->FilePath;

        if (std::filesystem::exists(path.string() + ".hblshader"))
        {
            return;
        }

        if (!std::filesystem::exists(path.parent_path()))
        {
            try
            {
                std::filesystem::create_directories(path.parent_path());
            }
            catch (std::exception& e)
            {
                HBL2_ERROR("Project directory creation failed: {0}", e.what());
            }
        }

        std::ofstream fout(path.string() + ".hblshader", std::ios::out | std::ios::trunc);

        ShaderDescriptor::RenderPipeline::PackedVariant variantHash = {};

        YAML::Emitter out;
        out << YAML::BeginMap;
        out << YAML::Key << "Shader" << YAML::Value;
        out << YAML::BeginMap;
        out << YAML::Key << "UUID" << YAML::Value << asset->UUID;
        out << YAML::Key << "Type" << YAML::Value << (uint32_t)shaderType;

        out << YAML::Key << "BindGroup" << YAML::Value << YAML::BeginMap;

        bool attachLightingModules = (shaderType == ShaderType::LIT);
        ShaderReflectionData reflectionData;
        ShaderUtilities::Get().Reflect(path.string(), &reflectionData, attachLightingModules);

        for (const auto& descriptorSet : reflectionData.descriptorSets)
        {
            if (descriptorSet.set != 2)
            {
                continue;
            }

            for (const auto& b : descriptorSet.bindings)
            {
                if (b.type == ShaderResourceType::UniformBuffer || b.type == ShaderResourceType::UniformBufferDynamicOffset)
                {
                    out << YAML::Key << b.name.c_str();
                    out << YAML::BeginMap;

                    for (const auto& m : b.members)
                    {
                        switch (m.typeInfo.base)
                        {
                        case MemberBaseType::Float:
                        {
                            if (m.typeInfo.isArray)
                            {
                                out << YAML::Key << m.name.c_str() << YAML::Value << YAML::BeginSeq;

                                for (uint32_t i = 0; i < m.typeInfo.arrayCount; ++i)
                                {
                                    if (m.typeInfo.cols == 1)
                                    {
                                        out << 0.0f;
                                    }
                                    else if (m.typeInfo.cols == 2)
                                    {
                                        out << glm::vec2(0.0f);
                                    }
                                    else if (m.typeInfo.cols == 3)
                                    {
                                        out << glm::vec3(0.0f);
                                    }
                                    else if (m.typeInfo.cols == 4)
                                    {
                                        out << glm::vec4(0.0f);
                                    }
                                }

                                out << YAML::EndSeq;
                            }
                            else
                            {
                                if (m.typeInfo.cols == 1)
                                {
                                    out << YAML::Key << m.name.c_str() << YAML::Value << 0.0f;
                                }
                                else if (m.typeInfo.cols == 2)
                                {
                                    out << YAML::Key << m.name.c_str() << YAML::Value << glm::vec2(0.0f);
                                }
                                else if (m.typeInfo.cols == 3)
                                {
                                    out << YAML::Key << m.name.c_str() << YAML::Value << glm::vec3(0.0f);
                                }
                                else if (m.typeInfo.cols == 4)
                                {
                                    out << YAML::Key << m.name.c_str() << YAML::Value << glm::vec4(0.0f);
                                }
                            }
                            break;
                        }
                        }
                    }

                    out << YAML::EndMap;
                }
                else if (b.type == ShaderResourceType::SampledTexture || b.type == ShaderResourceType::CombinedTextureSampler || b.type == ShaderResourceType::StorageTexture)
                {
                    out << YAML::Key << b.name.c_str() << YAML::Value << (UUID)0;
                }
            }
        }
        out << YAML::EndMap;

        out << YAML::Key << "Variants" << YAML::BeginSeq;
        out << YAML::BeginMap;
        out << YAML::Key << "Variant" << YAML::Value << variantHash.Key();

        out << YAML::Key << "RasterState";
        out << YAML::BeginMap;
        out << YAML::Key << "Topology" << YAML::Value << (int)Topology::TRIANGLE_LIST;
        out << YAML::Key << "PolygonMode" << YAML::Value << (int)PolygonMode::FILL;
        out << YAML::Key << "CullMode" << YAML::Value << (int)CullMode::BACK;
        out << YAML::Key << "FrontFace" << YAML::Value << (int)FrontFace::CLOCKWISE;
        out << YAML::EndMap;

        out << YAML::Key << "BlendState";
        out << YAML::BeginMap;
        out << YAML::Key << "Enabled" << YAML::Value << false;
        out << YAML::Key << "ColorOutputEnabled" << YAML::Value << true;
        out << YAML::EndMap;

        out << YAML::Key << "DepthState";
        out << YAML::BeginMap;
        out << YAML::Key << "Enabled" << YAML::Value << true;
        out << YAML::Key << "WriteEnabled" << YAML::Value << false;
        out << YAML::Key << "StencilEnabled" << YAML::Value << true;
        out << YAML::Key << "DepthTest" << YAML::Value << (int)Compare::LESS_OR_EQUAL;
        out << YAML::EndMap;

        out << YAML::Key << "ShaderConstantsState";
        out << YAML::BeginMap;
        out << YAML::Key << "ShaderConstantBool0" << YAML::Value << false;
        out << YAML::Key << "ShaderConstantBool1" << YAML::Value << false;
        out << YAML::Key << "ShaderConstantBool2" << YAML::Value << false;
        out << YAML::Key << "ShaderConstantBool3" << YAML::Value << false;
        out << YAML::Key << "ShaderConstantBool4" << YAML::Value << false;
        out << YAML::Key << "ShaderConstantBool5" << YAML::Value << false;
        out << YAML::Key << "ShaderConstantBool6" << YAML::Value << false;
        out << YAML::Key << "ShaderConstantBool7" << YAML::Value << false;
        out << YAML::EndMap;

        out << YAML::EndMap;
        out << YAML::EndSeq;

        out << YAML::EndMap;
        out << YAML::EndMap;

        fout << out.c_str();
        fout.close();
	}

	void ShaderSerializer::SerializeBindGroupResources(const ShaderDataDescriptor&& desc)
	{
        Asset* shaderAsset = AssetManager::Instance->GetAssetMetadata(m_Context);

        if (shaderAsset == nullptr)
        {
            return;
        }

        Handle<Shader> shaderHandle = AssetManager::Instance->GetAsset<Shader>(m_Context);

        const auto& filesystemPath = Project::GetAssetFileSystemPath(shaderAsset->FilePath);
        const auto& workingDirectory = Project::GetAssetDirectory().parent_path().parent_path();
        const auto& filePath = std::filesystem::exists(filesystemPath) ? filesystemPath : workingDirectory / shaderAsset->FilePath;

        YAML::Node root = YAML::LoadFile(filePath.string() + ".hblshader");

        // Clear previous entries.
        root["Shader"]["BindGroup"] = YAML::Node(YAML::NodeType::Sequence);
        YAML::Node bindGroup = root["Shader"]["BindGroup"];

        // Get reflection data.
        ShaderType type = (ShaderType)root["Shader"]["Type"].as<uint32_t>();
        bool attachLightingModules = (type == ShaderType::LIT);

        ShaderReflectionData reflectionData;
        ShaderUtilities::Get().Reflect(filePath.string(), &reflectionData, attachLightingModules);

        for (const auto& descriptorSet : reflectionData.descriptorSets)
        {
            if (descriptorSet.set != 1)
            {
                continue;
            }

            uint32_t bufferIndex = 0;
            uint32_t textureIndex = 0;

            const std::vector<uint8_t>& uniformBufferBytes = desc.Buffers[bufferIndex++];

            for (const auto& b : descriptorSet.bindings)
            {
                YAML::Node out;

                if (b.type == ShaderResourceType::UniformBuffer || b.type == ShaderResourceType::UniformBufferDynamicOffset)
                {
                    for (const auto& m : b.members)
                    {
                        const uint8_t* memberPtr = uniformBufferBytes.data() + m.offset;

                        switch (m.typeInfo.base)
                        {
                        case MemberBaseType::Float:
                        {
                            if (m.typeInfo.isArray)
                            {
                                const uint32_t stride = m.typeInfo.arrayCount > 0 ? m.size / m.typeInfo.arrayCount : 0;

                                for (uint32_t i = 0; i < m.typeInfo.arrayCount; ++i)
                                {
                                    const float* f = reinterpret_cast<const float*>(memberPtr + i * stride);

                                    if (m.typeInfo.cols == 1)
                                    {
                                        out[b.name.c_str()][m.name.c_str()].push_back(*f);
                                    }
                                    else if (m.typeInfo.cols == 2)
                                    {
                                        out[b.name.c_str()][m.name.c_str()].push_back(glm::vec2(f[0], f[1]));
                                    }
                                    else if (m.typeInfo.cols == 3)
                                    {
                                        out[b.name.c_str()][m.name.c_str()].push_back(glm::vec3(f[0], f[1], f[2]));
                                    }
                                    else if (m.typeInfo.cols == 4)
                                    {
                                        out[b.name.c_str()][m.name.c_str()].push_back(glm::vec4(f[0], f[1], f[2], f[3]));
                                    }
                                }
                            }
                            else
                            {
                                const float* f = reinterpret_cast<const float*>(memberPtr);

                                if (m.typeInfo.cols == 1)
                                {
                                    out[b.name.c_str()][m.name.c_str()] = *f;
                                }
                                else if (m.typeInfo.cols == 2)
                                {
                                    out[b.name.c_str()][m.name.c_str()] = glm::vec2(f[0], f[1]);
                                }
                                else if (m.typeInfo.cols == 3)
                                {
                                    out[b.name.c_str()][m.name.c_str()] = glm::vec3(f[0], f[1], f[2]);
                                }
                                else if (m.typeInfo.cols == 4)
                                {
                                    out[b.name.c_str()][m.name.c_str()] = glm::vec4(f[0], f[1], f[2], f[3]);
                                }
                            }
                            break;
                        }
                        }
                    }
                }
                else if (b.type == ShaderResourceType::SampledTexture || b.type == ShaderResourceType::CombinedTextureSampler || b.type == ShaderResourceType::StorageTexture)
                {
                    Handle<Asset> textureAssetHandle = Handle<Asset>::UnPack(desc.TextureAssets[textureIndex++]);

                    if (textureAssetHandle.IsValid())
                    {
                        Asset* asset = AssetManager::Instance->GetAssetMetadata(textureAssetHandle);
                        out[b.name.c_str()] = asset->UUID;
                    }
                    else
                    {
                        out[b.name.c_str()] = (UUID)0;
                    }

                }

                bindGroup.push_back(out);
            }
        }

        std::ofstream fout(filePath.string() + ".hblshader");
        fout << root;
        fout.close();
	}

	void ShaderSerializer::SerializeNewVariant(const ShaderDescriptor::RenderPipeline::PackedVariant& newVariant)
	{
        Asset* shaderAsset = AssetManager::Instance->GetAssetMetadata(m_Context);

        if (shaderAsset == nullptr)
        {
            return;
        }

        Handle<Shader> shaderHandle = AssetManager::Instance->GetAsset<Shader>(m_Context);

        const auto& filesystemPath = Project::GetAssetFileSystemPath(shaderAsset->FilePath);
        const auto& workingDirectory = Project::GetAssetDirectory().parent_path().parent_path();
        const auto& filePath = std::filesystem::exists(filesystemPath) ? filesystemPath : workingDirectory / shaderAsset->FilePath;

        YAML::Node root = YAML::LoadFile(filePath.string() + ".hblshader");
        YAML::Node variants = root["Shader"]["Variants"];

        uint64_t newVariantHash = newVariant.Key();

        if (!VariantExists(variants, newVariantHash))
        {
            HBL2_CORE_INFO("New variant added.");
            variants.push_back(VariantToYAMLNode(newVariantHash, newVariant));
            std::ofstream fout(filePath.string() + ".hblshader");
            fout << root;
            fout.close();
        }
        else
        {
            HBL2_CORE_INFO("Variant already exists.");
        }
	}
}
