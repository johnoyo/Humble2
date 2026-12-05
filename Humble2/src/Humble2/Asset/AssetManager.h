#pragma once

#include "Asset.h"
#include "Resources/Handle.h"
#include "Resources/RefHandle.h"
#include "Resources/RefCountedPool.h"

#include "Renderer/Device.h"

#include "Core/Allocators.h"

#include "Utilities/JobSystem.h"
#include "Utilities/Collections/FixedArray.h"
#include "Utilities/Collections/FixedHashMap.h"
#include "Utilities/Collections/StaticFunction.h"

#include <moodycamel/concurrentqueue.h>

namespace HBL2
{
	class Window;
	class EditorAssetManager;

	template<typename T>
	class ResourceTask
	{
	public:
		Handle<T> ResourceHandle = Handle<T>();

		ResourceTask<T>* Then(StaticFunction<void(Handle<T>), 64>&& workerThreadCb)
		{
			m_WorkerThreadCallback = std::move(workerThreadCb);
			return this;
		}

		void ThenOnMainThread(StaticFunction<void(Handle<T>), 64>&& mainThreadCb)
		{
			m_MainThreadCallback = std::move(mainThreadCb);			
		}

		inline const bool Finished() const { return m_Finished.load(std::memory_order_acquire); }

	private:
		friend class AssetManager;
		friend class EditorAssetManager;

		std::atomic_bool m_Finished = false;
		StaticFunction<void(Handle<T>), 64> m_WorkerThreadCallback;
		StaticFunction<void(Handle<T>), 64> m_MainThreadCallback;
	};

	enum class HBL2_API BuiltInShader : uint16_t
	{
		NONE = 0,
		INVALID,
		PRESENT,
		UNLIT,
		BLINN_PHONG,
		PBR,
		SHADOW_MAPPING_PRE_PASS,
		DEPTH_ONLY_PRE_PASS_MESH,
		DEPTH_ONLY_PRE_PASS_SPRITE,
		SKYBOX,
		TONE_MAPPING,
		EQUIRECTANGULAR_TO_SKYBOX,
		SKINNING,
		DEBUG_DRAW,
	};

	enum class HBL2_API BuiltInMaterial : uint16_t
	{
		NONE = 0,
		LIT = 0,
		UNLIT,
	};

	enum class HBL2_API BuiltInMesh : uint16_t
	{
		NONE = 0,
		PLANE,
		TESSELATED_PLANE,
		CUBE,
		SPHERE,
		CYLINDER,
		CAPSULE,
		TORUS,
	};

	// This enum is used mainly by the editor code when creating a new shader asset.
	// It provides the main shader types that can be created by the user.
	enum class HBL2_API ShaderAssetType : uint16_t
	{
		NONE = 0,
		SURFACE,
		COMPUTE,
		FULLSCREEN,
	};

	struct AssetManagerSpecification
	{
		uint32_t Assets = 1024;
	};

	class HBL2_API AssetManager
	{
	public:
		static AssetManager* Instance;

		AssetManager() = default;
		virtual ~AssetManager() = default;

		virtual void Initialize(const AssetManagerSpecification& spec) = 0;
		virtual void InitializeRT() = 0;
		virtual void CleanRT() = 0;
		void Dispatch();
		virtual void Clean();

		const AssetManagerSpecification& GetSpec() const;
		const AssetManagerSpecification GetUsageStats();

		const Span<const Handle<Asset>> GetBuiltInAssets() const;
		Handle<Asset> GetBuiltInShaderAsset(BuiltInShader shader);
		Handle<Asset> GetBuiltInMaterialAsset(BuiltInMaterial material);
		Handle<Asset> GetBuiltInMeshAsset(BuiltInMesh mesh);

		Handle<Asset> CreateMemoryOnlyAsset(const MemoryOnlyAssetDescriptor&& desc);
		void DeleteAsset(Handle<Asset> handle);
		void DeleteAssetImmediate(Handle<Asset> handle);
		Asset* GetAssetMetadata(Handle<Asset> handle) const;

		void Acquire(Handle<Asset> handle);
		void Release(Handle<Asset> handle);
		void PinAsset(Handle<Asset> handle);
		void UnpinAsset(Handle<Asset> handle);

		template<typename T>
		Handle<T> GetAsset(UUID assetUUID)
		{
			return GetAsset<T>(GetHandleFromUUID(assetUUID));
		}
		
		template<typename T>
		Handle<T> GetAsset(Handle<Asset> handle)
		{
			if (!IsAssetValid(handle))
			{
				return Handle<T>();
			}

			Asset* asset = GetAssetMetadata(handle);
			if (asset->Loaded)
			{
				return Handle<T>::UnPack(asset->Indentifier);
			}
			else
			{
				uint32_t packedHandle = LoadAsset(handle);
				return Handle<T>::UnPack(packedHandle);
			}

			return Handle<T>();
		}

		template<typename T>
		void GetAssetAsync(UUID assetUUID, ResourceTask<T>* resourceTask, JobContext* customJobCtx = nullptr)
		{
			return GetAssetAsync<T>(GetHandleFromUUID(assetUUID), resourceTask, customJobCtx);
		}

		template<typename T>
		void GetAssetAsync(Handle<Asset> assetHandle, ResourceTask<T>* resourceTask, JobContext* customJobCtx = nullptr)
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

			// Do not schedule job if the asset is loaded.
			if (IsAssetLoaded(assetHandle))
			{
				resourceTask->ResourceHandle = GetAsset<T>(assetHandle);
				resourceTask->m_Finished.store(true, std::memory_order_release);

				if (resourceTask->m_WorkerThreadCallback)
				{
					resourceTask->m_WorkerThreadCallback(resourceTask->ResourceHandle);
				}

				if (resourceTask->m_MainThreadCallback)
				{
					m_MainThreadCallbacks.enqueue(
						StaticFunction<void(void), 128>([cb = std::move(resourceTask->m_MainThreadCallback), handle = resourceTask->ResourceHandle]() mutable
						{
							cb(handle);
						}));
				}

				return;
			}

			JobContext& ctx = (customJobCtx == nullptr ? m_ResourceJobCtx : *customJobCtx);

			JobSystem::Get().Execute(ctx, [this, assetHandle, resourceTask]()
			{
				// NOTE: Keep an eye here, it may cause problems if we still load an asset while we change scenes!
				if (resourceTask != nullptr)
				{
					resourceTask->ResourceHandle = GetAsset<T>(assetHandle);
					resourceTask->m_Finished.store(true, std::memory_order_release);

					if (resourceTask->m_WorkerThreadCallback)
					{
						resourceTask->m_WorkerThreadCallback(resourceTask->ResourceHandle);
					}

					if (resourceTask->m_MainThreadCallback)
					{
						m_MainThreadCallbacks.enqueue(
							StaticFunction<void(void), 128>([cb = std::move(resourceTask->m_MainThreadCallback), handle = resourceTask->ResourceHandle]() mutable
							{
								cb(handle);
							}));
					}
				}
			});

			return;
		}

		template<typename T>
		void GetAssetAsync(UUID assetUUID, JobContext* customJobCtx = nullptr)
		{
			return GetAssetAsync<T>(GetHandleFromUUID(assetUUID), customJobCtx);
		}

		template<typename T>
		void GetAssetAsync(Handle<Asset> assetHandle, JobContext* customJobCtx = nullptr)
		{
			// Do not schedule job if the asset handle is invalid.
			if (!IsAssetValid(assetHandle))
			{
				return;
			}

			// Do not schedule job if the asset is loaded.
			if (IsAssetLoaded(assetHandle))
			{
				GetAsset<T>(assetHandle);
				return;
			}

			JobContext& ctx = (customJobCtx == nullptr ? m_ResourceJobCtx : *customJobCtx);

			JobSystem::Get().Execute(ctx, [this, assetHandle]()
			{
				// NOTE: Keep an eye here, it may cause problems if we still load an asset while we change scenes!
				GetAsset<T>(assetHandle);
			});

			return;
		}

		void WaitForAsyncJobs(JobContext* customJobCtx = nullptr);

		Span<const Handle<Asset>> GetRegisteredAssets() { return { m_RegisteredAssets.data(), m_RegisteredAssets.size() }; }

        Handle<Asset> GetHandleFromUUID(UUID assetUUID);

		virtual void RegisterAssets() = 0;
		virtual void DeregisterAssets() = 0;
		virtual bool IsAssetValid(Handle<Asset> handle) = 0;
		virtual bool IsAssetLoaded(Handle<Asset> handle) = 0;

	protected:
		virtual uint32_t LoadAsset(Handle<Asset> handle) = 0;
		virtual void UnloadAsset(Handle<Asset> handle) = 0;

		AssetManagerSpecification m_Spec;

		RefCountedPool<Asset, Asset> m_AssetPool;

		PoolReservation* m_Reservation = nullptr;
		Arena m_PoolArena;

		JobContext m_ResourceJobCtx;

		FixedHashMap<UUID, Handle<Asset>> m_RegisteredAssetMap;
		FixedArray<Handle<Asset>> m_RegisteredAssets;

		FixedArray<Handle<Asset>> m_BuiltInAssets;
		FixedHashMap<BuiltInShader, Handle<Asset>> m_BuiltInShaderAssets;
		FixedHashMap<BuiltInMesh, Handle<Asset>> m_BuiltInMeshAssets;
		Handle<Asset> m_LitMaterialAsset;
		Handle<Asset> m_UnlitMaterialAsset;

		moodycamel::ConcurrentQueue<StaticFunction<void(void), 128>> m_MainThreadCallbacks;
		moodycamel::ConcurrentQueue<StaticFunction<void(void), 64>> m_AssetDeleteCallbacks;
	};
}
