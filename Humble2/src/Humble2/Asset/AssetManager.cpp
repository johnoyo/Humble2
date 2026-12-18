#include "AssetManager.h"

#include "Project/Project.h"
#include "Utilities/ShaderUtilities.h"
#include "Utilities/MeshUtilities.h"

namespace HBL2
{
	AssetManager* AssetManager::Instance = nullptr;

	static ResourceType GetResourceType(AssetType assetType)
	{
		switch (assetType)
		{
		case AssetType::Texture:
			return ResourceType::Texture;
		case AssetType::Shader:
			return ResourceType::Shader;
		case AssetType::Material:
			return ResourceType::Material;
		case AssetType::Mesh:
			return ResourceType::Mesh;
		case AssetType::Scene:
			return ResourceType::Scene;
		case AssetType::Prefab:
			return ResourceType::Prefab;
		case AssetType::Script:
			return ResourceType::Script;
		case AssetType::Sound:
			return ResourceType::Sound;
		}

		return ResourceType::None;
	}

	void AssetManager::Dispatch()
	{
		// Drain main thread callbacks from async asset loading.
		{
			StaticFunction<void(void), 128> fn;
			while (m_MainThreadCallbacks.try_dequeue(fn))
			{
				fn();
			}
		}

		// Drain asset deletion queue.
		{
			StaticFunction<void(void), 64> fn;
			while (m_AssetDeleteCallbacks.try_dequeue(fn))
			{
				fn();
			}
		}
	}

	void AssetManager::Clean()
	{
		// Drain asset deletion queue.
		{
			StaticFunction<void(void), 64> fn;
			while (m_AssetDeleteCallbacks.try_dequeue(fn))
			{
				fn();
			}
		}

		DeregisterAssets();

		// Drain asset deletion queue again.
		{
			StaticFunction<void(void), 64> fn;
			while (m_AssetDeleteCallbacks.try_dequeue(fn))
			{
				fn();
			}
		}
	}

	const AssetManagerSpecification& AssetManager::GetSpec() const
	{
		return m_Spec;
	}

	const AssetManagerSpecification AssetManager::GetUsageStats()
	{
		AssetManagerSpecification currentSpec =
		{
			.Assets = m_AssetPool.FreeSlotCount(),
		};

		return currentSpec;
	}

	const Span<const Handle<Asset>> AssetManager::GetBuiltInAssets() const
	{
		return { m_BuiltInAssets.data(), m_BuiltInAssets.size() };
	}

	Handle<Asset> AssetManager::GetBuiltInShaderAsset(BuiltInShader shader)
	{
		return m_BuiltInShaderAssets[shader];
	}

	Handle<Asset> AssetManager::GetBuiltInMaterialAsset(BuiltInMaterial material)
	{
		return material == BuiltInMaterial::LIT ? m_LitMaterialAsset : m_UnlitMaterialAsset;
	}

	Handle<Asset> AssetManager::GetBuiltInMeshAsset(BuiltInMesh mesh)
	{
		return m_BuiltInMeshAssets[mesh];
	}

	Handle<Asset> AssetManager::CreateMemoryOnlyAsset(const MemoryOnlyAssetDescriptor&& desc)
	{
		Handle<Asset> handle = m_AssetPool.Insert(Asset(std::forward<const MemoryOnlyAssetDescriptor>(desc)));

		m_RegisteredAssets.push_back(handle);

		Asset* asset = GetAssetMetadata(handle);
		m_RegisteredAssetMap[asset->UUID] = handle;

		if (asset->Pinned)
		{
			Acquire(handle);
		}

		return handle;
	}

	void AssetManager::DeleteAsset(Handle<Asset> handle)
	{
		Asset* asset = GetAssetMetadata(handle);

		if (asset == nullptr)
		{
			return;
		}

		if (asset->Pinned)
		{
			Release(handle);
			asset->Pinned = false;

			return;
		}

		if (!ResourceManager::Instance->IsAlive(asset->Indentifier, GetResourceType(asset->Type)))
		{
			m_AssetDeleteCallbacks.enqueue(StaticFunction<void(void), 64>([this, handle]()
			{
				UnloadAsset(handle);
			}));
		}
	}

	void AssetManager::DeleteAssetImmediate(Handle<Asset> handle)
	{
		Asset* asset = GetAssetMetadata(handle);

		if (asset == nullptr)
		{
			return;
		}

		if (asset->Pinned)
		{
			Release(handle);
			asset->Pinned = false;

			return;
		}

		if (!ResourceManager::Instance->IsAlive(asset->Indentifier, GetResourceType(asset->Type)))
		{
			UnloadAsset(handle);
		}
	}

	Asset* AssetManager::GetAssetMetadata(Handle<Asset> handle) const
	{
		return m_AssetPool.Get(handle);
	}

	void AssetManager::Acquire(Handle<Asset> handle) const
	{
		Asset* asset = GetAssetMetadata(handle);

		if (asset == nullptr)
		{
			return;
		}

		ResourceManager::Instance->Acquire(asset->Indentifier, GetResourceType(asset->Type));
	}

	void AssetManager::Release(Handle<Asset> handle)
	{
		Asset* asset = GetAssetMetadata(handle);

		if (asset == nullptr)
		{
			return;
		}

		if (ResourceManager::Instance->Release(asset->Indentifier, GetResourceType(asset->Type)))
		{
			m_AssetDeleteCallbacks.enqueue(StaticFunction<void(void), 64>([this, handle]()
			{
				UnloadAsset(handle);
			}));
		}
	}

	void AssetManager::PinAsset(Handle<Asset> handle)
	{
		Asset* asset = GetAssetMetadata(handle);

		if (asset == nullptr)
		{
			return;
		}

		if (asset->Pinned)
		{
			return;
		}

		asset->Pinned = true;
		Acquire(handle);
	}

	void AssetManager::UnpinAsset(Handle<Asset> handle)
	{
		Asset* asset = GetAssetMetadata(handle);

		if (asset == nullptr)
		{
			return;
		}

		if (!asset->Pinned)
		{
			return;
		}

		asset->Pinned = false;
		Release(handle);
	}

	void AssetManager::WaitForAsyncJobs(JobContext* customJobCtx)
	{
		JobContext& ctx = (customJobCtx == nullptr ? m_ResourceJobCtx : *customJobCtx);
		JobSystem::Get().Wait(ctx);
	}

	Handle<Asset> AssetManager::GetHandleFromUUID(UUID assetUUID)
	{
		Handle<Asset> assetHandle;

		auto it = m_RegisteredAssetMap.find(assetUUID);
		if (it != m_RegisteredAssetMap.end())
		{
			assetHandle = it->second;
		}

		return assetHandle;
	}
}
