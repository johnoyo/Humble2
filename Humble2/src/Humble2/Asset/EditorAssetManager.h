#pragma once

#include "AssetManager.h"

#include "Utilities/ShaderUtilities.h"
#include "Utilities/TextureUtilities.h"
#include "Utilities/MeshUtilities.h"

#include "Scene/SceneSerializer.h"
#include "Project/Project.h"
#include "Prefab/Prefab.h"

#include "Utilities/Collections/Span.h"

#include <yaml-cpp/yaml.h>

namespace HBL2
{
	class HBL2_API EditorAssetManager final : public AssetManager
	{
	public:
		virtual ~EditorAssetManager() = default;

		virtual void Initialize(const AssetManagerSpecification& spec) override;
		virtual void InitializeRT() override;
		virtual void CleanRT() override;
		virtual void Clean() override;

		virtual bool IsAssetValid(Handle<Asset> handle) override;
		virtual bool IsAssetLoaded(Handle<Asset> handle) override;

		virtual void RegisterAssets() override;
		virtual void DeregisterAssets() override;

		Handle<Asset> CreateAsset(const AssetDescriptor&& desc);
		Handle<Asset> RegisterAsset(const std::filesystem::path& assetPath);
		void CreateAssetPack();

		UUID GetUUIDFromPath(const std::filesystem::path& assetPath);

		template<typename T>
		Handle<T> ReloadAsset(UUID assetUUID)
		{
			return ReloadAsset<T>(GetHandleFromUUID(assetUUID));
		}

		template<typename T>
		Handle<T> ReloadAsset(Handle<Asset> assetHandle)
		{
			if (!IsAssetValid(assetHandle))
			{
				return Handle<T>();
			}

			// Load from scratch first, if the asset is not loaded.
			if (!IsAssetLoaded(assetHandle))
			{
				LoadAsset(assetHandle);
			}

			uint32_t packedHandle = ReloadAsset(assetHandle);
			return Handle<T>::UnPack(packedHandle);
		}

		template<typename T>
		void ReloadAssetAsync(UUID assetUUID, ResourceTask<T>* resourceTask, JobContext* customJobCtx = nullptr)
		{
			return ReloadAssetAsync<T>(GetHandleFromUUID(assetUUID), resourceTask, customJobCtx);
		}

		template<typename T>
		void ReloadAssetAsync(Handle<Asset> assetHandle, ResourceTask<T>* resourceTask, JobContext* customJobCtx = nullptr)
		{
			// Do not schedule job if the asset handle is invalid.
			if (!IsAssetValid(assetHandle))
			{
				return;
			}

			// Do not schedule job if the resource task provided is null.
			if (resourceTask == nullptr)
			{
				return;
			}

			resourceTask->m_Finished.store(false, std::memory_order_release);

			// Load from scratch first, if the asset is not loaded.
			if (!IsAssetLoaded(assetHandle))
			{
				JobContext assetLoadCtx;

				GetAssetAsync<T>(assetHandle, &assetLoadCtx);

				WaitForAsyncJobs(&assetLoadCtx);
			}

			JobContext& ctx = (customJobCtx == nullptr ? m_ResourceJobCtx : *customJobCtx);

			JobSystem::Get().Execute(ctx, [this, assetHandle, resourceTask]()
			{
				// NOTE: Keep an eye here, it may cause problems if we still reload an asset while we change scenes!
				if (resourceTask != nullptr)
				{
					resourceTask->ResourceHandle = ReloadAsset<T>(assetHandle);
					resourceTask->m_Finished.store(true, std::memory_order_release);

					if (resourceTask->m_WorkerThreadCallback)
					{
						resourceTask->m_WorkerThreadCallback(resourceTask->ResourceHandle);
					}
				}
			});

			return;
		}

		template<typename T>
		void ReloadAssetAsync(UUID assetUUID, JobContext* customJobCtx = nullptr)
		{
			return ReloadAssetAsync<T>(GetHandleFromUUID(assetUUID), customJobCtx);
		}

		template<typename T>
		void ReloadAssetAsync(Handle<Asset> assetHandle, JobContext* customJobCtx = nullptr)
		{
			// Do not schedule job if the asset handle is invalid.
			if (!IsAssetValid(assetHandle))
			{
				return;
			}

			// Load from scratch first, if the asset is not loaded.
			if (!IsAssetLoaded(assetHandle))
			{
				JobContext assetLoadCtx;

				GetAssetAsync<T>(assetHandle, &assetLoadCtx);

				WaitForAsyncJobs(&assetLoadCtx);
			}

			JobContext& ctx = (customJobCtx == nullptr ? m_ResourceJobCtx : *customJobCtx);

			JobSystem::Get().Execute(ctx, [this, assetHandle]()
			{
				// NOTE: Keep an eye here, it may cause problems if we still reload an asset while we change scenes!
				ReloadAsset<T>(assetHandle);
			});

			return;
		}

		void SaveAsset(UUID assetUUID);
        
		void SaveAsset(Handle<Asset> handle);
        
        void SaveAssetAsync(UUID assetUUID, JobContext* customJobCtx = nullptr);
        
        void SaveAssetAsync(Handle<Asset> assetHandle, JobContext* customJobCtx = nullptr);
        
		void DestroyAsset(Handle<Asset> handle);

	protected:
		virtual uint32_t LoadAsset(Handle<Asset> handle) override;
		virtual void UnloadAsset(Handle<Asset> handle) override;

	private:
		uint32_t ReloadAsset(Handle<Asset> handle);

		void RegisterBuiltInShaderAssets();
		void UnregisterBuiltInShaderAssets();
		void RegisterBuiltInMaterialAssets();
		void UnregisterBuiltInMaterialAssets();
		void RegisterBuiltInMeshAssets();
		void UnregisterBuiltInMeshAssets();

		void CreateTextureMetadata(Asset* asset);
		void CreateShaderMetadata(Asset* asset);
		void CreateMaterialMetadata(Asset* asset);
		void CreateMeshMetadata(Asset* asset);
		void CreateSceneMetadata(Asset* asset);
		void CreateScriptMetadata(Asset* asset);
		void CreateSoundMetadata(Asset* asset);
		void CreatePrefabMetadata(Asset* asset);

		Handle<Texture> ImportTexture(Asset* asset);
		Handle<Shader> ImportShader(Asset* asset);
		Handle<Material> ImportMaterial(Asset* asset);
		Handle<Mesh> ImportMesh(Asset* asset);
		Handle<Scene> ImportScene(Asset* asset);
		Handle<Script> ImportScript(Asset* asset);
		Handle<Sound> ImportSound(Asset* asset);
		Handle<Prefab> ImportPrefab(Asset* asset);

		Handle<Texture> ReimportTexture(Asset* asset);
		Handle<Shader> ReimportShader(Asset* asset);
		Handle<Material> ReimportMaterial(Asset* asset);
		Handle<Mesh> ReimportMesh(Asset* asset);
		Handle<Prefab> ReimportPrefab(Asset* asset);

		void SaveMaterial(Asset* asset);
		void SaveScene(Asset* asset);
		void SaveTexture(Asset* asset);
		void SaveScript(Asset* asset);
		void SaveSound(Asset* asset);
		void SavePrefab(Asset* asset);

		bool DestroyTexture(Asset* asset);
		bool DestroyShader(Asset* asset);
		bool DestroyMaterial(Asset* asset);
		bool DestroyMesh(Asset* asset);
		bool DestroyScript(Asset* asset);
		bool DestroyScene(Asset* asset);
		bool DestroySound(Asset* asset);
		bool DestroyPrefab(Asset* asset);

		void UnloadTexture(Asset* asset);
		void UnloadShader(Asset* asset);
		void UnloadMesh(Asset* asset);
		void UnloadMaterial(Asset* asset);
		void UnloadScript(Asset* asset);
		void UnloadScene(Asset* asset);
		void UnloadSound(Asset* asset);
		void UnloadPrefab(Asset* asset);

	private:
		FixedHashMap<std::filesystem::path, UUID> m_RegisteredAssetPathToUUIDMap;
	};
}
