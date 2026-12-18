#include "ResourceManager.h"

namespace HBL2
{
	ResourceManager* ResourceManager::Instance = nullptr;

	void ResourceManager::Initialize(const ResourceManagerSpecification& spec)
	{
		m_ReimportDependenciesPool.Initialize(spec.ReimportDependencies);
		
		m_MeshPool.Initialize(spec.Meshes);
		m_MaterialPool.Initialize(spec.Materials);
		m_ScenePool.Initialize(spec.Scenes);
		m_ScriptPool.Initialize(spec.Scripts);
		m_SoundPool.Initialize(spec.Sounds);
		m_PrefabPool.Initialize(spec.Prefabs);
		m_AnimationClipPool.Initialize(spec.AnimationClips);
		m_SkeletonPool.Initialize(spec.Skeletons);
	}

	void ResourceManager::HashCombine(uint64_t& hash, uint64_t value)
	{
		// Golden ratio constant, spreads bits and breaks commutativity
		hash ^= value + 0x9e3779b97f4a7c15ULL + (hash << 6) + (hash >> 2);
	}

	const ResourceManagerSpecification& ResourceManager::GetSpec() const
	{
		return m_Spec;
	}

	ResourceDeletionQueue& ResourceManager::GetDeletionQueue()
	{
		return m_DeletionQueue;
	}

	void ResourceManager::Flush(uint64_t currentFrame)
	{
		m_DeletionQueue.Flush(currentFrame);
	}

	void ResourceManager::FlushAll()
	{
		m_DeletionQueue.FlushAll();
	}

	void ResourceManager::InitializeRT()
	{
		WhiteTexture = CreateTexture({
			.debugName = "white-texture",
			.dimensions = { 1.0f, 1.0f, 1.0f },
			.usage = { TextureUsage::SAMPLED, TextureUsage::COPY_DST },
			.aspect = TextureAspect::COLOR,
			.initialData = nullptr,
		});
	}

	void ResourceManager::CleanRT()
	{
		DeleteTexture(WhiteTexture);
	}

	// Mesh
	Handle<Mesh> ResourceManager::CreateMesh(const MeshDescriptorEx&& desc)
	{
		return m_MeshPool.Insert(std::forward<const MeshDescriptorEx>(desc));
	}
	Handle<Mesh> ResourceManager::CreateMesh(const MeshDescriptor&& desc)
	{
		return m_MeshPool.Insert(std::forward<const MeshDescriptor>(desc));
	}
	void ResourceManager::ReimportMesh(Handle<Mesh> handle, const MeshDescriptor&& desc)
	{
		Mesh* mesh = m_MeshPool.Get(handle);
		if (mesh != nullptr)
		{
			mesh->Reimport(std::forward<const MeshDescriptor>(desc));
		}
	}
	void ResourceManager::ReimportMesh(Handle<Mesh> handle, const MeshDescriptorEx&& desc)
	{
		Mesh* mesh = m_MeshPool.Get(handle);
		if (mesh != nullptr)
		{
			mesh->Reimport(std::forward<const MeshDescriptorEx>(desc));
		}
	}
	void ResourceManager::DeleteMesh(Handle<Mesh> handle)
	{
		if (!m_MeshPool.IsAlive(handle))
		{
			m_MeshPool.MarkClosed(handle);
			m_MeshPool.Remove(handle);
		}
	}
	Mesh* ResourceManager::GetMesh(Handle<Mesh> handle) const
	{
		return m_MeshPool.Get(handle);
	}

	// Materials
	Handle<Material> ResourceManager::CreateMaterial(const MaterialDescriptor&& desc)
	{
		return m_MaterialPool.Insert(std::forward<const MaterialDescriptor>(desc));
	}
	Handle<Material> ResourceManager::CreateMaterial(const MaterialDescriptorAlt&& desc)
	{
		return m_MaterialPool.Insert(std::forward<const MaterialDescriptorAlt>(desc));
	}
	void ResourceManager::ReimportMaterial(Handle<Material> handle, const MaterialDescriptor&& desc)
	{
		Material* mat = m_MaterialPool.Get(handle);
		if (mat != nullptr)
		{
			mat->Reimport(std::forward<const MaterialDescriptor>(desc));
		}
	}
	void ResourceManager::DeleteMaterial(Handle<Material> handle)
	{
		if (!m_MaterialPool.IsAlive(handle))
		{
			m_MaterialPool.MarkClosed(handle);

			Material* mat = m_MaterialPool.Get(handle);
			if (mat != nullptr)
			{
				mat->Destroy();
			}

			m_MaterialPool.Remove(handle);
		}
	}
	Material* ResourceManager::GetMaterial(Handle<Material> handle) const
	{
		return m_MaterialPool.Get(handle);
	}

	// Scenes
	Handle<Scene> ResourceManager::CreateScene(const SceneDescriptor&& desc)
	{
		return m_ScenePool.Insert(std::forward<const SceneDescriptor>(desc));
	}
	void ResourceManager::DeleteScene(Handle<Scene> handle)
	{
		if (!m_ScenePool.IsAlive(handle))
		{
			m_ScenePool.MarkClosed(handle);
			m_ScenePool.Remove(handle);
		}
	}
	Scene* ResourceManager::GetScene(Handle<Scene> handle) const
	{
		return m_ScenePool.Get(handle);
	}

	// Scripts
	Handle<Script> ResourceManager::ResourceManager::CreateScript(const ScriptDescriptor&& desc)
	{
		return m_ScriptPool.Insert(std::forward<const ScriptDescriptor>(desc));
	}
	void ResourceManager::DeleteScript(Handle<Script> handle)
	{
		if (!m_ScriptPool.IsAlive(handle))
		{
			m_ScriptPool.MarkClosed(handle);
			m_ScriptPool.Remove(handle);
		}
	}
	Script* ResourceManager::GetScript(Handle<Script> handle) const
	{
		return m_ScriptPool.Get(handle);
	}

	// Sounds
	Handle<Sound> ResourceManager::CreateSound(const SoundDescriptor&& desc)
	{
		return m_SoundPool.Insert(std::forward<const SoundDescriptor>(desc));
	}
	void ResourceManager::DeleteSound(Handle<Sound> handle)
	{
		if (!m_SoundPool.IsAlive(handle))
		{
			m_SoundPool.MarkClosed(handle);
			m_SoundPool.Remove(handle);
		}
	}
	Sound* ResourceManager::GetSound(Handle<Sound> handle) const
	{
		return m_SoundPool.Get(handle);
	}

	// Prefabs
	Handle<Prefab> ResourceManager::CreatePrefab(const PrefabDescriptor&& desc)
	{
		return m_PrefabPool.Insert(std::forward<const PrefabDescriptor>(desc));
	}
	void ResourceManager::DeletePrefab(Handle<Prefab> handle)
	{
		if (!m_PrefabPool.IsAlive(handle))
		{
			m_PrefabPool.MarkClosed(handle);
			m_PrefabPool.Remove(handle);
		}
	}
	Prefab* ResourceManager::GetPrefab(Handle<Prefab> handle) const
	{
		return m_PrefabPool.Get(handle);
	}

	// AnimationClips
	Handle<AnimationClip> ResourceManager::CreateAnimationClip(const AnimationClipDescriptor&& desc)
	{
		return m_AnimationClipPool.Insert(std::forward<const AnimationClipDescriptor>(desc));
	}

	void ResourceManager::DeleteAnimationClip(Handle<AnimationClip> handle)
	{
		m_AnimationClipPool.Remove(handle);
	}

	AnimationClip* ResourceManager::GetAnimationClip(Handle<AnimationClip> handle) const
	{
		return m_AnimationClipPool.Get(handle);
	}

	// Skeletons
	Handle<Skeleton> ResourceManager::CreateSkeleton(const SkeletonDescriptor&& desc)
	{
		return m_SkeletonPool.Insert(std::forward<const SkeletonDescriptor>(desc));
	}

	void ResourceManager::DeleteSkeleton(Handle<Skeleton> handle)
	{
		m_SkeletonPool.Remove(handle);
	}

	Skeleton* ResourceManager::GetSkeleton(Handle<Skeleton> handle) const
	{
		return m_SkeletonPool.Get(handle);
	}

	void ResourceManager::Acquire(uint32_t packedHandle, ResourceType resourceType)
	{
		if (resourceType == ResourceType::Mesh)
		{
			Handle<Mesh> handle = Handle<Mesh>::UnPack(packedHandle);
			m_MeshPool.Acquire(handle);
		}
		else if (resourceType == ResourceType::Material)
		{
			Handle<Material> handle = Handle<Material>::UnPack(packedHandle);
			m_MaterialPool.Acquire(handle);
		}
		else if (resourceType == ResourceType::Scene)
		{
			Handle<Scene> handle = Handle<Scene>::UnPack(packedHandle);
			m_ScenePool.Acquire(handle);
		}
		else if (resourceType == ResourceType::Prefab)
		{
			Handle<Prefab> handle = Handle<Prefab>::UnPack(packedHandle);
			m_PrefabPool.Acquire(handle);
		}
		else if (resourceType == ResourceType::Sound)
		{
			Handle<Sound> handle = Handle<Sound>::UnPack(packedHandle);
			m_SoundPool.Acquire(handle);
		}
		else if (resourceType == ResourceType::Script)
		{
			Handle<Script> handle = Handle<Script>::UnPack(packedHandle);
			m_ScriptPool.Acquire(handle);
		}
	}

	bool ResourceManager::Release(uint32_t packedHandle, ResourceType resourceType)
	{
		if (resourceType == ResourceType::Mesh)
		{
			Handle<Mesh> handle = Handle<Mesh>::UnPack(packedHandle);

			if (m_MeshPool.Release(handle))
			{
				DeleteMesh(handle);
				return true;
			}
		}
		else if (resourceType == ResourceType::Material)
		{
			Handle<Material> handle = Handle<Material>::UnPack(packedHandle);

			if (m_MaterialPool.Release(handle))
			{
				DeleteMaterial(handle);
				return true;
			}
		}
		else if (resourceType == ResourceType::Scene)
		{
			Handle<Scene> handle = Handle<Scene>::UnPack(packedHandle);

			if (m_ScenePool.Release(handle))
			{
				DeleteScene(handle);
				return true;
			}
		}
		else if (resourceType == ResourceType::Prefab)
		{
			Handle<Prefab> handle = Handle<Prefab>::UnPack(packedHandle);

			if (m_PrefabPool.Release(handle))
			{
				DeletePrefab(handle);
				return true;
			}
		}
		else if (resourceType == ResourceType::Sound)
		{
			Handle<Sound> handle = Handle<Sound>::UnPack(packedHandle);

			if (m_SoundPool.Release(handle))
			{
				DeleteSound(handle);
				return true;
			}
		}
		else if (resourceType == ResourceType::Script)
		{
			Handle<Script> handle = Handle<Script>::UnPack(packedHandle);

			if (m_ScriptPool.Release(handle))
			{
				DeleteScript(handle);
				return true;
			}
		}

		return false;
	}

	bool ResourceManager::IsAlive(uint32_t packedHandle, ResourceType resourceType)
	{
		if (resourceType == ResourceType::Mesh)
		{
			Handle<Mesh> handle = Handle<Mesh>::UnPack(packedHandle);

			return m_MeshPool.IsAlive(handle);
		}
		else if (resourceType == ResourceType::Material)
		{
			Handle<Material> handle = Handle<Material>::UnPack(packedHandle);

			return m_MaterialPool.IsAlive(handle);
		}
		else if (resourceType == ResourceType::Scene)
		{
			Handle<Scene> handle = Handle<Scene>::UnPack(packedHandle);

			return m_ScenePool.IsAlive(handle);
		}
		else if (resourceType == ResourceType::Prefab)
		{
			Handle<Prefab> handle = Handle<Prefab>::UnPack(packedHandle);

			return m_PrefabPool.IsAlive(handle);
		}
		else if (resourceType == ResourceType::Sound)
		{
			Handle<Sound> handle = Handle<Sound>::UnPack(packedHandle);

			return m_SoundPool.IsAlive(handle);
		}
		else if (resourceType == ResourceType::Script)
		{
			Handle<Script> handle = Handle<Script>::UnPack(packedHandle);

			return m_ScriptPool.IsAlive(handle);
		}

		return false;
	}

	uint64_t ResourceManager::GetBindGroupHash(const BindGroupDescriptor& desc)
	{
		uint64_t hash = 0;

		uint64_t bufferHash = 0x517cc1b727220a95ULL;
		uint64_t textureHash = 0x9e3779b97f4a7c15ULL;

		for (const auto& bufferEntry : desc.buffers)
		{
			HashCombine(bufferHash, bufferEntry.buffer.HashKey() + typeid(Buffer).hash_code());
			HashCombine(bufferHash, bufferEntry.byteOffset);
			HashCombine(bufferHash, bufferEntry.range);
		}

		for (const auto& textureEntry : desc.textures)
		{
			HashCombine(textureHash, textureEntry.texture.HashKey() + typeid(Texture).hash_code());
			HashCombine(textureHash, static_cast<uint64_t>(textureEntry.desiredLayout));
		}

		HashCombine(hash, bufferHash);
		HashCombine(hash, textureHash);
		HashCombine(hash, desc.layout.HashKey());

		return hash;
	}
	uint64_t ResourceManager::GetBindGroupLayoutHash(const BindGroupLayoutDescriptor& desc)
	{
		uint64_t hash = 0;

		uint64_t bufferHash = 0x517cc1b727220a95ULL;
		uint64_t textureHash = 0x9e3779b97f4a7c15ULL;

		for (const auto& bufferEntry : desc.bufferBindings)
		{
			HashCombine(bufferHash, bufferEntry.slot);
			HashCombine(bufferHash, static_cast<uint64_t>(bufferEntry.type));
			HashCombine(bufferHash, static_cast<uint64_t>(bufferEntry.visibility.GetRaw()));
		}

		for (const auto& texture : desc.textureBindings)
		{
			HashCombine(textureHash, texture.slot);
			HashCombine(textureHash, static_cast<uint64_t>(texture.type));
			HashCombine(textureHash, static_cast<uint64_t>(texture.visibility.GetRaw()));
		}

		HashCombine(hash, bufferHash);
		HashCombine(hash, textureHash);

		return hash;
	}
}
