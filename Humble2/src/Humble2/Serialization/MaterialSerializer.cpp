#include "MaterialSerializer.h"

#include "Asset/EditorAssetManager.h"
#include "Utilities/YamlUtilities.h"

namespace HBL2
{
	MaterialSerializer::MaterialSerializer(Handle<Asset> materialAsset)
		: m_Context(materialAsset)
	{

	}

	void MaterialSerializer::SerializeMetadata(uint32_t materialType, bool autoImported)
	{
        Asset* asset = AssetManager::Instance->GetAssetMetadata(m_Context);

        const auto& filesystemPath = Project::GetAssetFileSystemPath(asset->FilePath);
        const auto& workingDirectory = Project::GetAssetDirectory().parent_path().parent_path();
        const auto& path = std::filesystem::exists(filesystemPath) ? filesystemPath : workingDirectory / asset->FilePath;

        if (std::filesystem::exists(path.string() + ".hblmat"))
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
                HBL2_ERROR("Material metadata directory creation failed: {0}", e.what());
            }
        }

        std::ofstream fout(path.string() + ".hblmat", std::ios::out | std::ios::trunc);

        YAML::Emitter out;
        out << YAML::BeginMap;
        out << YAML::Key << "Material" << YAML::Value;
        out << YAML::BeginMap;
        out << YAML::Key << "UUID" << YAML::Value << asset->UUID;
        out << YAML::Key << "Type" << YAML::Value << materialType;
        out << YAML::Key << "AutoImported" << YAML::Value << autoImported;
        out << YAML::EndMap;
        out << YAML::EndMap;
        fout << out.c_str();
        fout.close();
	}

	void MaterialSerializer::Serialize(const MaterialDataDescriptor&& desc)
	{
        const auto& path = HBL2::Project::GetAssetFileSystemPath(AssetManager::Instance->GetAssetMetadata(m_Context)->FilePath);

        if (!std::filesystem::exists(path.parent_path()))
        {
            try
            {
                std::filesystem::create_directories(path.parent_path());
            }
            catch (std::exception& e)
            {
                HBL2_ERROR("Material directory creation failed: {0}", e.what());
            }
        }

        std::ofstream fout(path, std::ios::out | std::ios::trunc);

        YAML::Emitter out;
        out << YAML::BeginMap;
        out << YAML::Key << "Material" << YAML::Value;
        out << YAML::BeginMap;

        if (desc.ShaderAssetHandle.IsValid())
        {
            Asset* asset = AssetManager::Instance->GetAssetMetadata(desc.ShaderAssetHandle);
            out << YAML::Key << "Shader" << YAML::Value << asset->UUID;
        }
        else
        {
            out << YAML::Key << "Shader" << YAML::Value << (UUID)0;
        }

        out << YAML::Key << "BindGroup" << YAML::Value << YAML::BeginMap;

        for (auto& descriptorSet : desc.ReflectionData->descriptorSets)
        {
            if (descriptorSet.set != 2)
            {
                continue;
            }

            uint32_t bufferIndex = 0;
            uint32_t textureIndex = 0;

            for (const auto& b : descriptorSet.bindings)
            {
                if (b.type == ShaderResourceType::UniformBuffer || b.type == ShaderResourceType::UniformBufferDynamicOffset)
                {
                    const std::vector<uint8_t>& uniformBufferBytes = desc.Buffers[bufferIndex++];

                    out << YAML::Key << b.name.c_str();
                    out << YAML::BeginMap;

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

                                out << YAML::Key << m.name.c_str() << YAML::Value << YAML::BeginSeq;

                                for (uint32_t i = 0; i < m.typeInfo.arrayCount; ++i)
                                {
                                    const float* f = reinterpret_cast<const float*>(memberPtr + i * stride);

                                    if (m.typeInfo.cols == 1)
                                    {
                                        out << *f;
                                    }
                                    else if (m.typeInfo.cols == 2)
                                    {
                                        out << glm::vec2(f[0], f[1]);
                                    }
                                    else if (m.typeInfo.cols == 3)
                                    {
                                        out << glm::vec3(f[0], f[1], f[2]);
                                    }
                                    else if (m.typeInfo.cols == 4)
                                    {
                                        out << glm::vec4(f[0], f[1], f[2], f[3]);
                                    }
                                }

                                out << YAML::EndSeq;
                            }
                            else
                            {
                                const float* f = reinterpret_cast<const float*>(memberPtr);

                                if (m.typeInfo.cols == 1)
                                {
                                    out << YAML::Key << m.name.c_str() << YAML::Value << *f;
                                }
                                else if (m.typeInfo.cols == 2)
                                {
                                    out << YAML::Key << m.name.c_str() << YAML::Value << glm::vec2(f[0], f[1]);
                                }
                                else if (m.typeInfo.cols == 3)
                                {
                                    out << YAML::Key << m.name.c_str() << YAML::Value << glm::vec3(f[0], f[1], f[2]);
                                }
                                else if (m.typeInfo.cols == 4)
                                {
                                    out << YAML::Key << m.name.c_str() << YAML::Value << glm::vec4(f[0], f[1], f[2], f[3]);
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
                    Handle<Asset> textureAssetHandle = Handle<Asset>::UnPack(desc.TextureAssets[textureIndex++]);

                    if (textureAssetHandle.IsValid())
                    {
                        Asset* asset = AssetManager::Instance->GetAssetMetadata(textureAssetHandle);
                        out << YAML::Key << b.name.c_str() << YAML::Value << asset->UUID;
                    }
                    else
                    {
                        out << YAML::Key << b.name.c_str() << YAML::Value << (UUID)0;
                    }
                }
            }
        }
        out << YAML::EndMap;

        out << YAML::Key << "RasterState";
        out << YAML::BeginMap;
        out << YAML::Key << "Topology" << YAML::Value << (int)desc.VariantHash.topology;
        out << YAML::Key << "PolygonMode" << YAML::Value << (int)desc.VariantHash.polygonMode;
        out << YAML::Key << "CullMode" << YAML::Value << (int)desc.VariantHash.cullMode;
        out << YAML::Key << "FrontFace" << YAML::Value << (int)desc.VariantHash.frontFace;
        out << YAML::EndMap;

        out << YAML::Key << "BlendState";
        out << YAML::BeginMap;
        out << YAML::Key << "Enabled" << YAML::Value << (bool)desc.VariantHash.blendEnabled;
        out << YAML::Key << "ColorOutputEnabled" << YAML::Value << (bool)desc.VariantHash.colorOutput;
        out << YAML::EndMap;

        out << YAML::Key << "DepthState";
        out << YAML::BeginMap;
        out << YAML::Key << "Enabled" << YAML::Value << (bool)desc.VariantHash.depthEnabled;
        out << YAML::Key << "WriteEnabled" << YAML::Value << (bool)desc.VariantHash.depthWrite;
        out << YAML::Key << "StencilEnabled" << YAML::Value << (bool)desc.VariantHash.stencilEnabled;
        out << YAML::Key << "DepthTest" << YAML::Value << (int)desc.VariantHash.depthCompare;
        out << YAML::EndMap;

        out << YAML::Key << "ShaderConstantsState";
        out << YAML::BeginMap;
        out << YAML::Key << "ShaderConstantBool0" << YAML::Value << (bool)desc.VariantHash.shaderConstantBool0;
        out << YAML::Key << "ShaderConstantBool1" << YAML::Value << (bool)desc.VariantHash.shaderConstantBool1;
        out << YAML::Key << "ShaderConstantBool2" << YAML::Value << (bool)desc.VariantHash.shaderConstantBool2;
        out << YAML::Key << "ShaderConstantBool3" << YAML::Value << (bool)desc.VariantHash.shaderConstantBool3;
        out << YAML::Key << "ShaderConstantBool4" << YAML::Value << (bool)desc.VariantHash.shaderConstantBool4;
        out << YAML::Key << "ShaderConstantBool5" << YAML::Value << (bool)desc.VariantHash.shaderConstantBool5;
        out << YAML::Key << "ShaderConstantBool6" << YAML::Value << (bool)desc.VariantHash.shaderConstantBool6;
        out << YAML::Key << "ShaderConstantBool7" << YAML::Value << (bool)desc.VariantHash.shaderConstantBool7;
        out << YAML::EndMap;

        out << YAML::EndMap;
        out << YAML::EndMap;

        fout << out.c_str();
        fout.close();
	}

	void MaterialSerializer::SerializeShaderResourceAsset(Handle<Asset> shaderAssetHandle)
	{
        Asset* asset = AssetManager::Instance->GetAssetMetadata(m_Context);
        Handle<Material> materialHandle = Handle<Material>::UnPack(asset->Indentifier);

        if (!materialHandle.IsValid())
        {
            HBL2_CORE_ERROR("Could not save asset {0} at path: {1}, because the handle is invalid.", asset->DebugName, asset->FilePath.string());
            return;
        }

        Material* mat = ResourceManager::Instance->GetMaterial(materialHandle);

        std::fstream ioStream(Project::GetAssetFileSystemPath(asset->FilePath), std::ios::in | std::ios::out);

        if (!ioStream.is_open())
        {
            HBL2_CORE_ERROR("Material file not found: {0}", Project::GetAssetFileSystemPath(asset->FilePath));
            return;
        }

        std::stringstream ss;
        ss << ioStream.rdbuf();

        YAML::Node data = YAML::Load(ss.str());
        if (!data["Material"].IsDefined())
        {
            HBL2_CORE_TRACE("Material file: {0}, is not in correct format!", ss.str());
            ioStream.close();
            return;
        }

        auto materialProperties = data["Material"];
        if (materialProperties)
        {
            Asset* shaderAsset = AssetManager::Instance->GetAssetMetadata(shaderAssetHandle);

            if (shaderAsset != nullptr)
            {
                materialProperties["Shader"] = shaderAsset->UUID;
            }
        }

        ioStream.seekg(0, std::ios::beg);
        ioStream << data;

        ioStream.close();
	}
}
