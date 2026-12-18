#pragma once

#include "Handle.h"
#include "RefHandle.h"
#include "Pool.h"
#include "RefCountedPool.h"
#include "Types.h"
#include "TypeDescriptors.h"
#include "ResourceDeletionQueue.h"

#include "Animation/AnimationClip.h"
#include "Animation/AnimationSkeleton.h"

#include "Scene/Scene.h"
#include "Sound/Sound.h"
#include "Script/Script.h"
#include "Prefab/Prefab.h"

#include "Utilities/Collections/ByteSpan.h"

#include <cstring>
#include <stdint.h>

namespace HBL2
{
	class CommandBuffer;

	struct ResourceManagerSpecification
	{
		uint32_t Textures = 128;
		uint32_t Buffers = 512;
		uint32_t Shaders = 64;
		uint32_t BindGroups = 128;
		uint32_t BindGroupLayouts = 32;
		uint32_t RenderPass = 64;
		uint32_t RenderPassLayouts = 32;
		uint32_t Meshes = 256;
		uint32_t Materials = 64;
		uint32_t Scenes = 16;
		uint32_t Scripts = 32;
		uint32_t Sounds = 32;
		uint32_t Prefabs = 64;
		uint32_t AnimationClips = 64;
		uint32_t Skeletons = 64;
		uint32_t ReimportDependencies = 1024;
	};

	struct ReimportDependency
	{
		struct Description
		{
			uint32_t PackedResource = 0;
			ResourceType ResourceType = ResourceType::None;
		};

		Description Resource;
		Description Dependent;

		void Invalidate()
		{
			Resource.PackedResource = 0;
			Resource.ResourceType = ResourceType::None;

			Dependent.PackedResource = 0;
			Dependent.ResourceType = ResourceType::None;
		}
	};

	class HBL2_API ResourceManager
	{
	public:
		static ResourceManager* Instance;

		ResourceManager() = default;
		virtual ~ResourceManager() = default;

		template<typename TResource, typename TDependent>
		Handle<ReimportDependency> AddReimportDependency(Handle<TResource> resourceHandle, Handle<TDependent> dependentHandle)
		{
			return m_ReimportDependenciesPool.Insert(ReimportDependency{
				{ resourceHandle.Pack(), GetResourceType<TResource>() },
				{ dependentHandle.Pack(), GetResourceType<TDependent>() }
			});
		}
		void RemoveReimportDependency(Handle<ReimportDependency> handle)
		{
			ReimportDependency* dep = m_ReimportDependenciesPool.Get(handle);
			if (dep != nullptr)
			{
				dep->Invalidate();
			}

			m_ReimportDependenciesPool.Remove(handle);
		}

		template<typename T>
		constexpr ResourceType GetResourceType()
		{
			if constexpr (std::same_as<T, Mesh>) return ResourceType::Mesh;
			if constexpr (std::same_as<T, Material>) return ResourceType::Material;
			if constexpr (std::same_as<T, Shader>) return ResourceType::Shader;
			if constexpr (std::same_as<T, Buffer>) return ResourceType::Buffer;
			if constexpr (std::same_as<T, Texture>) return ResourceType::Texture;
			if constexpr (std::same_as<T, Prefab>) return ResourceType::Prefab;
			if constexpr (std::same_as<T, Script>) return ResourceType::Script;
			if constexpr (std::same_as<T, Sound>) return ResourceType::Sound;
			if constexpr (std::same_as<T, Scene>) return ResourceType::Scene;
			if constexpr (std::same_as<T, BindGroup>) return ResourceType::BindGroup;
			if constexpr (std::same_as<T, BindGroupLayout>) return ResourceType::BindGroupLayout;
			if constexpr (std::same_as<T, RenderPass>) return ResourceType::RenderPass;
			if constexpr (std::same_as<T, RenderPassLayout>) return ResourceType::RenderPassLayout;
			if constexpr (std::same_as<T, AnimationClip>) return ResourceType::AnimationClip;
			if constexpr (std::same_as<T, Skeleton>) return ResourceType::Skeleton;

			return ResourceType::None;
		}

		const ResourceManagerSpecification& GetSpec() const;
		ResourceDeletionQueue& GetDeletionQueue();
		void Flush(uint64_t currentFrame);
		void FlushAll();

		virtual void Initialize(const ResourceManagerSpecification& spec);
		virtual const ResourceManagerSpecification GetUsageStats() = 0;
		virtual void Clean() = 0;
				
		void InitializeRT();
		void CleanRT();

		// Textures
		virtual Handle<Texture> CreateTexture(const TextureDescriptor&& desc) = 0;
		virtual void ReimportTexture(Handle<Texture> handle, const TextureDescriptor&& desc) = 0;
		virtual void DeleteTexture(Handle<Texture> handle) = 0;
		virtual void UpdateTexture(Handle<Texture> handle, const Span<const std::byte>& bytes) = 0;
		virtual void CopyTextureToHostBuffer(Handle<Texture> handle, ByteSpan& outBuffer) = 0;
		virtual void ChangeTextureView(Handle<Texture> handle, const TextureViewDescriptor&& desc) = 0;
		virtual void TransitionTextureLayout(CommandBuffer* commandBuffer, Handle<Texture> handle, TextureLayout currentLayout, TextureLayout newLayout) = 0;
		virtual glm::vec3 GetTextureDimensions(Handle<Texture> handle) = 0;
		virtual void* GetTextureData(Handle<Texture> handle) = 0;

		// Buffers
		virtual Handle<Buffer> CreateBuffer(const BufferDescriptor&& desc) = 0;
		virtual void DeleteBuffer(Handle<Buffer> handle) = 0;
		virtual bool GetBufferData(Handle<Buffer> handle, ByteSpan& outBufferBytes, uint64_t offset = 0) = 0;
		virtual uint32_t GetBufferByteSize(Handle<Buffer> handle) = 0;
		virtual void SetBufferData(Handle<Buffer> buffer, intptr_t offset, void* newData) = 0;
		virtual void SetBufferData(Handle<BindGroup> bindGroup, uint32_t bufferIndex, void* newData) = 0;
		virtual void MapBufferData(Handle<Buffer> buffer, intptr_t offset, intptr_t size) = 0;
		virtual void MapBufferData(Handle<BindGroup> bindGroup, uint32_t bufferIndex, intptr_t offset = 0, intptr_t size = 0) = 0;

		// Shaders
		virtual Handle<Shader> CreateShader(const ShaderDescriptor&& desc) = 0;
		virtual void RecompileShader(Handle<Shader> handle, const ShaderDescriptor&& desc) = 0;
		virtual void DeleteShader(Handle<Shader> handle) = 0;
		virtual uint64_t GetOrAddShaderVariant(Handle<Shader> handle, const ShaderDescriptor::RenderPipeline::PackedVariant& variantDesc) = 0;
		virtual void SetShaderGlobalBindGroup(Handle<Shader> handle, Handle<BindGroup> bindGroupHandle) = 0;
		virtual Handle<BindGroup> GetShaderGlobalBindGroup(Handle<Shader> handle) = 0;

		// BindGroups
		virtual Handle<BindGroup> CreateBindGroup(const BindGroupDescriptor&& desc) = 0;
		virtual void DeleteBindGroup(Handle<BindGroup> handle) = 0;
		virtual void UpdateBindGroup(Handle<BindGroup> handle) = 0;
		virtual uint64_t GetBindGroupHash(Handle<BindGroup> handle) = 0;
		uint64_t GetBindGroupHash(const BindGroupDescriptor& desc);

		// BindGroupLayouts
		virtual Handle<BindGroupLayout> CreateBindGroupLayout(const BindGroupLayoutDescriptor&& desc) = 0;
		virtual void DeleteBindGroupLayout(Handle<BindGroupLayout> handle) = 0;
		virtual uint64_t GetBindGroupLayoutHash(Handle<BindGroupLayout> handle) = 0;
		uint64_t GetBindGroupLayoutHash(const BindGroupLayoutDescriptor& desc);

		// RenderPass
		virtual Handle<RenderPass> CreateRenderPass(const RenderPassDescriptor&& desc) = 0;
		virtual void DeleteRenderPass(Handle<RenderPass> handle) = 0;
        virtual void RecreateRenderPassFrameBuffer(Handle<RenderPass> handle, const FrameBufferDescriptor&& desc) = 0;

		// RenderPassLayouts
		virtual Handle<RenderPassLayout> CreateRenderPassLayout(const RenderPassLayoutDescriptor&& desc) = 0;
		virtual void DeleteRenderPassLayout(Handle<RenderPassLayout> handle) = 0;

		// Meshes	
		Handle<Mesh> CreateMesh(const MeshDescriptorEx&& desc);
		Handle<Mesh> CreateMesh(const MeshDescriptor&& desc);
		void ReimportMesh(Handle<Mesh> handle, const MeshDescriptor&& desc);
		void ReimportMesh(Handle<Mesh> handle, const MeshDescriptorEx&& desc);
		void DeleteMesh(Handle<Mesh> handle);
		Mesh* GetMesh(Handle<Mesh> handle) const;

		// Materials
		Handle<Material> CreateMaterial(const MaterialDescriptor&& desc);
		Handle<Material> CreateMaterial(const MaterialDescriptorAlt&& desc);
		void ReimportMaterial(Handle<Material> handle, const MaterialDescriptor&& desc);
		void DeleteMaterial(Handle<Material> handle);
		Material* GetMaterial(Handle<Material> handle) const;
		
		// Scenes
		Handle<Scene> CreateScene(const SceneDescriptor&& desc);
		void DeleteScene(Handle<Scene> handle);
		Scene* GetScene(Handle<Scene> handle) const;

		// Scripts
		Handle<Script> CreateScript(const ScriptDescriptor&& desc);
		void DeleteScript(Handle<Script> handle);
		Script* GetScript(Handle<Script> handle) const;

		// Sounds
		Handle<Sound> CreateSound(const SoundDescriptor&& desc);
		void DeleteSound(Handle<Sound> handle);
		Sound* GetSound(Handle<Sound> handle) const;

		// Prefabs
		Handle<Prefab> CreatePrefab(const PrefabDescriptor&& desc);
		void DeletePrefab(Handle<Prefab> handle);
		Prefab* GetPrefab(Handle<Prefab> handle) const;

		// AnimationClips
		Handle<AnimationClip> CreateAnimationClip(const AnimationClipDescriptor&& desc);
		void DeleteAnimationClip(Handle<AnimationClip> handle);
		AnimationClip* GetAnimationClip(Handle<AnimationClip> handle) const;

		// Skeletons
		Handle<Skeleton> CreateSkeleton(const SkeletonDescriptor&& desc);
		void DeleteSkeleton(Handle<Skeleton> handle);
		Skeleton* GetSkeleton(Handle<Skeleton> handle) const;

		virtual void Acquire(uint32_t packedHandle, ResourceType resourceType);
		virtual bool Release(uint32_t packedHandle, ResourceType resourceType);
		virtual bool IsAlive(uint32_t packedHandle, ResourceType resourceType);

		Handle<Texture> WhiteTexture;

	protected:
		void HashCombine(uint64_t& hash, uint64_t value);

		ResourceDeletionQueue m_DeletionQueue;
		ResourceManagerSpecification m_Spec;

		RefCountedPool<Mesh, Mesh> m_MeshPool;
		RefCountedPool<Material, Material> m_MaterialPool;
		RefCountedPool<Scene, Scene> m_ScenePool;
		RefCountedPool<Script, Script> m_ScriptPool;
		RefCountedPool<Sound, Sound> m_SoundPool;
		RefCountedPool<Prefab, Prefab> m_PrefabPool;
		Pool<AnimationClip, AnimationClip> m_AnimationClipPool;
		Pool<Skeleton, Skeleton> m_SkeletonPool;

		Pool<ReimportDependency, ReimportDependency> m_ReimportDependenciesPool;
	};
}
