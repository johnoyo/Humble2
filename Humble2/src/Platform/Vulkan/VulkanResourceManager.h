#pragma once

#include "Resources/ResourceManager.h"

#include "Resources/Pool.h"
#include "Resources/SplitPool.h"
#include "Resources/RefCountedPool.h"
#include "Resources/RefCountedSplitPool.h"
#include "Resources/Types.h"
#include "Resources/TypeDescriptors.h"

#include "Resources/VulkanBuffer.h"
#include "Resources/VulkanShader.h"
#include "Resources/VulkanTexture.h"
#include "Resources/VulkanBindGroup.h"
#include "Resources/VulkanBindGroupLayout.h"
#include "Resources/VulkanRenderPass.h"
#include "Resources/VulkanRenderPassLayout.h"

namespace HBL2
{
	class VulkanResourceManager final : public ResourceManager
	{
	public:
		virtual ~VulkanResourceManager() = default;

		virtual void Initialize(const ResourceManagerSpecification& spec) override;
		virtual const ResourceManagerSpecification GetUsageStats() override;
		virtual void Clean() override;

		// Textures
		virtual Handle<Texture> CreateTexture(const TextureDescriptor&& desc) override;
		virtual void ReimportTexture(Handle<Texture> handle, const TextureDescriptor&& desc) override;
		virtual void DeleteTexture(Handle<Texture> handle) override;
		virtual void UpdateTexture(Handle<Texture> handle, const Span<const std::byte>& bytes) override;
		virtual void CopyTextureToHostBuffer(Handle<Texture> handle, ByteSpan& outBuffer) override;
		virtual void ChangeTextureView(Handle<Texture> handle, const TextureViewDescriptor&& desc) override;
		virtual void TransitionTextureLayout(CommandBuffer* commandBuffer, Handle<Texture> handle, TextureLayout currentLayout, TextureLayout newLayout) override;
		virtual glm::vec3 GetTextureDimensions(Handle<Texture> handle) override;
		virtual void* GetTextureData(Handle<Texture> handle) override;
		VulkanTexture* GetTexture(Handle<Texture> handle) const;

		// Buffers
		virtual Handle<Buffer> CreateBuffer(const BufferDescriptor&& desc) override;
		virtual void DeleteBuffer(Handle<Buffer> handle) override;
		virtual bool GetBufferData(Handle<Buffer> handle, ByteSpan& outBufferBytes, uint64_t offset = 0) override;
		virtual uint32_t GetBufferByteSize(Handle<Buffer> handle) override;
		virtual void SetBufferData(Handle<Buffer> buffer, intptr_t offset, void* newData) override;
		virtual void SetBufferData(Handle<BindGroup> bindGroup, uint32_t bufferIndex, void* newData) override;
		virtual void MapBufferData(Handle<Buffer> buffer, intptr_t offset, intptr_t size) override;
		virtual void MapBufferData(Handle<BindGroup> bindGroup, uint32_t bufferIndex, intptr_t offset = 0, intptr_t size = 0) override;
		VulkanBuffer GetBuffer(Handle<Buffer> handle) const;
		VulkanBufferHot* GetBufferHot(Handle<Buffer> handle) const;
		VulkanBufferCold* GetBufferCold(Handle<Buffer> handle) const;

		// Shaders
		virtual Handle<Shader> CreateShader(const ShaderDescriptor&& desc) override;
		virtual void RecompileShader(Handle<Shader> handle, const ShaderDescriptor&& desc) override;
		virtual void DeleteShader(Handle<Shader> handle) override;
		virtual uint64_t GetOrAddShaderVariant(Handle<Shader> handle, const ShaderDescriptor::RenderPipeline::PackedVariant& variantDesc) override;
		virtual void SetShaderGlobalBindGroup(Handle<Shader> handle, Handle<BindGroup> bindGroupHandle) override;
		virtual Handle<BindGroup> GetShaderGlobalBindGroup(Handle<Shader> handle) override;
		VulkanShader GetShader(Handle<Shader> handle) const;
		VulkanShaderHot* GetShaderHot(Handle<Shader> handle) const;
		VulkanShaderCold* GetShaderCold(Handle<Shader> handle) const;

		// BindGroups
		virtual Handle<BindGroup> CreateBindGroup(const BindGroupDescriptor&& desc) override;
		virtual void DeleteBindGroup(Handle<BindGroup> handle) override;
		virtual void UpdateBindGroup(Handle<BindGroup> handle) override;
		virtual uint64_t GetBindGroupHash(Handle<BindGroup> handle) override;
		VulkanBindGroup GetBindGroup(Handle<BindGroup> handle) const;
		VulkanBindGroupHot* GetBindGroupHot(Handle<BindGroup> handle) const;
		VulkanBindGroupCold* GetBindGroupCold(Handle<BindGroup> handle) const;

		// BindGroupsLayouts
		virtual Handle<BindGroupLayout> CreateBindGroupLayout(const BindGroupLayoutDescriptor&& desc) override;
		virtual void DeleteBindGroupLayout(Handle<BindGroupLayout> handle) override;
		virtual uint64_t GetBindGroupLayoutHash(Handle<BindGroupLayout> handle) override;
		VulkanBindGroupLayout* GetBindGroupLayout(Handle<BindGroupLayout> handle) const;

		// RenderPass
		virtual Handle<RenderPass> CreateRenderPass(const RenderPassDescriptor&& desc) override;
		virtual void DeleteRenderPass(Handle<RenderPass> handle) override;
        virtual void RecreateRenderPassFrameBuffer(Handle<RenderPass> handle, const FrameBufferDescriptor&& desc) override;
		VulkanRenderPass* GetRenderPass(Handle<RenderPass> handle) const;

		// RenderPassLayouts
		virtual Handle<RenderPassLayout> CreateRenderPassLayout(const RenderPassLayoutDescriptor&& desc) override;
		virtual void DeleteRenderPassLayout(Handle<RenderPassLayout> handle) override;
		VulkanRenderPassLayout* GetRenderPassLayout(Handle<RenderPassLayout> handle) const;

		virtual void Acquire(uint32_t packedHandle, ResourceType resourceType) override;
		virtual bool Release(uint32_t packedHandle, ResourceType resourceType) override;
		virtual bool IsAlive(uint32_t packedHandle, ResourceType resourceType) override;

	private:
		RefCountedPool<VulkanTexture, Texture> m_TexturePool;
		RefCountedSplitPool<VulkanBufferHot, VulkanBufferCold, Buffer> m_BufferSplitPool;
		RefCountedSplitPool<VulkanShaderHot, VulkanShaderCold, Shader> m_ShaderSplitPool;
		RefCountedSplitPool<VulkanBindGroupHot, VulkanBindGroupCold, BindGroup> m_BindGroupSplitPool;
		RefCountedPool<VulkanBindGroupLayout, BindGroupLayout> m_BindGroupLayoutPool;
		Pool<VulkanRenderPass, RenderPass> m_RenderPassPool;
		Pool<VulkanRenderPassLayout, RenderPassLayout> m_RenderPassLayoutPool;

		friend class VulkanRenderer; // This is required for a hack to create the swapchain images in the VulkanRenderer
	};
}
