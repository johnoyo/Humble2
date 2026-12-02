#include "MeshUtilities.h"

#include "Project/Project.h"
#include "Asset/EditorAssetManager.h"
#include "Utilities/ShaderUtilities.h"

#include <yaml-cpp/yaml.h>

namespace HBL2
{
	MeshUtilities* MeshUtilities::s_Instance = nullptr;
	
	MeshUtilities& MeshUtilities::Get()
	{
		HBL2_CORE_ASSERT(s_Instance != nullptr, "MeshUtilities::s_Instance is null! Call MeshUtilities::Initialize before use.");
		return *s_Instance;
	}

	void MeshUtilities::Initialize()
	{
		HBL2_CORE_ASSERT(s_Instance == nullptr, "MeshUtilities::s_Instance is not null! MeshUtilities::Initialize has been called twice.");
		s_Instance = new MeshUtilities;
		s_Instance->m_UFbxLoader = new UFbxLoader;
		s_Instance->m_FastGltfLoader = new FastGltfLoader;
	}

	void MeshUtilities::Shutdown()
	{
		HBL2_CORE_ASSERT(s_Instance != nullptr, "MeshUtilities::s_Instance is null!");

		delete s_Instance->m_UFbxLoader;
		s_Instance->m_UFbxLoader = nullptr;

		delete s_Instance->m_FastGltfLoader;
		s_Instance->m_FastGltfLoader = nullptr;

		delete s_Instance;
		s_Instance = nullptr;
	}

	MeshUtilities::MeshUtilities()
	{
		m_Reservation = Allocator::Arena.Reserve("MeshUtilitiesPool", 128_KB);
		m_Arena.Initialize(&Allocator::Arena, 128_KB, m_Reservation);
	}

	Handle<Mesh> MeshUtilities::Load(const std::filesystem::path& path)
    {
		const std::string& extension = path.filename().extension().string();

		if (extension == ".obj" || extension == ".fbx" || extension == ".FBX")
		{
			return m_UFbxLoader->Load(path);
		}
		else if (extension == ".gltf" || extension == ".glb")
		{
			return m_FastGltfLoader->Load(path);
		}

		return Handle<Mesh>();
    }

	void MeshUtilities::Reload(Asset* asset)
	{
		const std::string& extension = asset->FilePath.extension().string();

		if (extension == ".obj" || extension == ".fbx" || extension == ".FBX")
		{
			m_UFbxLoader->Reload(asset);
		}
		else if (extension == ".gltf" || extension == ".glb")
		{
			m_FastGltfLoader->Reload(asset);
		}
	}

	void MeshUtilities::GetShaderAssetHandleAndReflectionData(Handle<Asset>& shaderAssetHandle, ShaderReflectionData* shaderReflectionData, bool isPBR)
	{
		if (!isPBR)
		{
			auto shaderAssetHandles = AssetManager::Instance->GetBuiltInAssets();
			auto blinnPhongHandle = AssetManager::Instance->GetBuiltInShaderAsset(BuiltInShader::BLINN_PHONG);

			for (auto h : shaderAssetHandles)
			{
				Asset* asset = AssetManager::Instance->GetAssetMetadata(h);
				if (asset != nullptr && asset->Indentifier == blinnPhongHandle.Pack() && asset->Type == AssetType::Shader)
				{
					shaderAssetHandle = h;
					break;
				}
			}
		}
		else
		{
			auto shaderAssetHandles = AssetManager::Instance->GetBuiltInAssets();
			auto pbrHandle = AssetManager::Instance->GetBuiltInShaderAsset(BuiltInShader::PBR);

			for (auto h : shaderAssetHandles)
			{
				Asset* asset = AssetManager::Instance->GetAssetMetadata(h);
				if (asset != nullptr && asset->Indentifier == pbrHandle.Pack() && asset->Type == AssetType::Shader)
				{
					shaderAssetHandle = h;
					break;
				}
			}
		}

		if (shaderAssetHandle.IsValid())
		{
			Asset* shaderAsset = AssetManager::Instance->GetAssetMetadata(shaderAssetHandle);

			const auto& shaderFileSystemPath = Project::GetAssetFileSystemPath(shaderAsset->FilePath);
			const std::filesystem::path& shaderPath = std::filesystem::exists(shaderFileSystemPath) ? shaderFileSystemPath : shaderAsset->FilePath;

			ShaderUtilities::Get().Reflect(shaderPath.string(), shaderReflectionData, true);
		}
	}
}

