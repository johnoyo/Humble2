#include "VulkanResourceManager.h"

namespace HBL2
{
	void VulkanResourceManager::Initialize(const ResourceManagerSpecification& spec)
	{
		m_Spec = spec;

		ResourceManager::Initialize(m_Spec);

		m_TexturePool.Initialize(m_Spec.Textures);
		m_BufferSplitPool.Initialize(m_Spec.Buffers);
		m_ShaderSplitPool.Initialize(m_Spec.Shaders);
		m_BindGroupSplitPool.Initialize(m_Spec.BindGroups);
		m_BindGroupLayoutPool.Initialize(m_Spec.BindGroupLayouts);
		m_RenderPassPool.Initialize(m_Spec.RenderPass);
		m_RenderPassLayoutPool.Initialize(m_Spec.RenderPassLayouts);
	}
	const ResourceManagerSpecification VulkanResourceManager::GetUsageStats()
	{
		ResourceManagerSpecification currentSpec =
		{
			.Textures = m_TexturePool.FreeSlotCount(),
			.Buffers = m_BufferSplitPool.FreeSlotCount(),
			.Shaders = m_ShaderSplitPool.FreeSlotCount(),
			.BindGroups = m_BindGroupSplitPool.FreeSlotCount(),
			.BindGroupLayouts = m_BindGroupLayoutPool.FreeSlotCount(),
			.RenderPass = m_RenderPassPool.FreeSlotCount(),
			.RenderPassLayouts = m_RenderPassLayoutPool.FreeSlotCount(),
			.Meshes = m_MeshPool.FreeSlotCount(),
			.Materials = m_MaterialPool.FreeSlotCount(),
			.Scenes = m_ScenePool.FreeSlotCount(),
			.Scripts = m_ScriptPool.FreeSlotCount(),
			.Sounds = m_SoundPool.FreeSlotCount(),
			.Prefabs = m_PrefabPool.FreeSlotCount(),
		};

		return currentSpec;
	}
	void VulkanResourceManager::Clean()
	{
	}

	// Textures
	Handle<Texture> VulkanResourceManager::CreateTexture(const TextureDescriptor&& desc)
	{
		return m_TexturePool.Insert(std::forward<const TextureDescriptor>(desc));
	}
	void VulkanResourceManager::ReimportTexture(Handle<Texture> handle, const TextureDescriptor&& desc)
	{
		VulkanTexture* texture = GetTexture(handle);
		if (texture != nullptr)
		{
			texture->Reimport(std::forward<const TextureDescriptor>(desc), true);

			// TODO: Add a device wait idle here, sicne we get a crash if we update the bind group while the command buffer is in a pending state.
			for (const auto& dependencyDesc : m_ReimportDependenciesPool.GetDataPool())
			{
				if (dependencyDesc.Resource.ResourceType == ResourceType::Texture && dependencyDesc.Resource.PackedResource == handle.Pack())
				{
					if (dependencyDesc.Dependent.ResourceType == ResourceType::BindGroup)
					{
						Handle<BindGroup> bindGroupHandle = Handle<BindGroup>::UnPack(dependencyDesc.Dependent.PackedResource);
						UpdateBindGroup(bindGroupHandle);
					}
				}
			}
		}
	}
	void VulkanResourceManager::DeleteTexture(Handle<Texture> handle)
	{
		if (!m_TexturePool.IsAlive(handle))
		{
			m_TexturePool.MarkClosed(handle);

			m_DeletionQueue.Push(Renderer::Instance->GetFrameNumber(), [=, this]()
			{
				VulkanTexture* texture = GetTexture(handle);
				if (texture != nullptr)
				{
					texture->Destroy();
					m_TexturePool.Remove(handle);
				}
			});
		}
	}
	void VulkanResourceManager::UpdateTexture(Handle<Texture> handle, const Span<const std::byte>& bytes)
	{
		VulkanTexture* texture = GetTexture(handle);
		if (texture != nullptr)
		{
			texture->Update(bytes);
		}
	}
	void VulkanResourceManager::CopyTextureToHostBuffer(Handle<Texture> handle, ByteSpan& outBuffer)
	{
		VulkanTexture* texture = GetTexture(handle);
		if (texture != nullptr)
		{
			texture->CopyToHostBuffer(outBuffer);
		}
	}
	void VulkanResourceManager::ChangeTextureView(Handle<Texture> handle, const TextureViewDescriptor&& desc)
	{
		VulkanTexture* texture = GetTexture(handle);
		if (texture != nullptr)
		{
			texture->ChangeTextureView(std::forward<const TextureViewDescriptor>(desc));
		}
	}
	void VulkanResourceManager::TransitionTextureLayout(CommandBuffer* commandBuffer, Handle<Texture> handle, TextureLayout currentLayout, TextureLayout newLayout)
	{
		VulkanTexture* texture = GetTexture(handle);
		if (texture != nullptr)
		{
			texture->TransitionLayout((VulkanCommandBuffer*)commandBuffer, currentLayout, newLayout);
		}
	}
	glm::vec3 VulkanResourceManager::GetTextureDimensions(Handle<Texture> handle)
	{
		VulkanTexture* texture = GetTexture(handle);
		if (texture != nullptr)
		{
			return { texture->Extent.width, texture->Extent.height, texture->Extent.depth };
		}

		return { 0.f, 0.f, 0.f };
	}
	void* VulkanResourceManager::GetTextureData(Handle<Texture> handle)
	{
		return nullptr;
	}
	VulkanTexture* VulkanResourceManager::GetTexture(Handle<Texture> handle) const
	{
		return m_TexturePool.Get(handle);
	}

	// Buffers
	Handle<Buffer> VulkanResourceManager::CreateBuffer(const BufferDescriptor&& desc)
	{
		VulkanBuffer buffer;
		Handle<Buffer> bufferHandle = m_BufferSplitPool.Insert(&buffer.Hot, &buffer.Cold);
		buffer.Initialize(std::forward<const BufferDescriptor>(desc));
		return bufferHandle;
	}
	void VulkanResourceManager::DeleteBuffer(Handle<Buffer> handle)
	{
		if (!m_BufferSplitPool.IsAlive(handle))
		{
			m_BufferSplitPool.MarkClosed(handle);

			m_DeletionQueue.Push(Renderer::Instance->GetFrameNumber(), [=, this]()
			{
				VulkanBuffer buffer = GetBuffer(handle);
				if (buffer.IsValid())
				{
					buffer.Destroy();
					m_BufferSplitPool.Remove(handle);
				}
			});
		}
	}
	bool VulkanResourceManager::GetBufferData(Handle<Buffer> handle, ByteSpan& outBufferBytes, uint64_t offset)
	{
		VulkanBuffer vulkanBuffer = GetBuffer(handle);

		if (!vulkanBuffer.IsValid())
		{
			return false;
		}

		return vulkanBuffer.ReadBack(outBufferBytes, offset);
	}
	uint32_t VulkanResourceManager::GetBufferByteSize(Handle<Buffer> handle)
	{
		VulkanBufferHot* vulkanBuffer = GetBufferHot(handle);

		if (vulkanBuffer != nullptr)
		{
			return vulkanBuffer->ByteSize;
		}

		return 0;
	}
	void VulkanResourceManager::SetBufferData(Handle<Buffer> buffer, intptr_t offset, void* newData)
	{
		VulkanBufferHot* vulkanBuffer = GetBufferHot(buffer);
		vulkanBuffer->Data = (void*)((char*)newData + offset);
	}
	void VulkanResourceManager::SetBufferData(Handle<BindGroup> bindGroup, uint32_t bufferIndex, void* newData)
	{
		VulkanBindGroupCold* vulkanBindGroupCold = GetBindGroupCold(bindGroup);
		if (bufferIndex < vulkanBindGroupCold->Buffers.size())
		{
			SetBufferData(vulkanBindGroupCold->Buffers[bufferIndex].buffer.Get(), vulkanBindGroupCold->Buffers[bufferIndex].byteOffset, newData);
		}
	}
	void VulkanResourceManager::MapBufferData(Handle<Buffer> buffer, intptr_t offset, intptr_t size)
	{
		VulkanRenderer* renderer = (VulkanRenderer*)Renderer::Instance;

		VulkanBufferHot* vulkanBuffer = GetBufferHot(buffer);

		if (vulkanBuffer == nullptr)
		{
			return;
		}

		void* data;
		vmaMapMemory(renderer->GetAllocator(), vulkanBuffer->Allocation, &data);
		memcpy((void*)((char*)data + offset), (void*)((char*)vulkanBuffer->Data + offset), size);
		vmaUnmapMemory(renderer->GetAllocator(), vulkanBuffer->Allocation);
	}
	void VulkanResourceManager::MapBufferData(Handle<BindGroup> bindGroup, uint32_t bufferIndex, intptr_t offset, intptr_t size)
	{
		VulkanBindGroupCold* vulkanBindGroupCold = GetBindGroupCold(bindGroup);
		if (vulkanBindGroupCold != nullptr && bufferIndex < vulkanBindGroupCold->Buffers.size())
		{
			if (size != 0)
			{
				MapBufferData(vulkanBindGroupCold->Buffers[bufferIndex].buffer.Get(), offset, size);
				return;
			}

			VulkanBufferHot* vulkanBuffer = GetBufferHot(vulkanBindGroupCold->Buffers[bufferIndex].buffer.Get());

			if (vulkanBuffer != nullptr)
			{
				MapBufferData(vulkanBindGroupCold->Buffers[bufferIndex].buffer.Get(), offset, vulkanBuffer->ByteSize);
			}
		}
	}
	VulkanBuffer VulkanResourceManager::GetBuffer(Handle<Buffer> handle) const
	{
		VulkanBuffer buffer;
		if (m_BufferSplitPool.Get(handle, &buffer.Hot, &buffer.Cold))
		{
			return buffer;
		}

		return {};
	}
	VulkanBufferHot* VulkanResourceManager::GetBufferHot(Handle<Buffer> handle) const
	{
		return m_BufferSplitPool.GetHot(handle);
	}
	VulkanBufferCold* VulkanResourceManager::GetBufferCold(Handle<Buffer> handle) const
	{
		return m_BufferSplitPool.GetCold(handle);
	}

	// Shaders
	Handle<Shader> VulkanResourceManager::CreateShader(const ShaderDescriptor&& desc)
	{
		VulkanShader shader;
		Handle<Shader> shaderHandle = m_ShaderSplitPool.Insert(&shader.Hot, &shader.Cold);
		shader.Initialize(std::forward<const ShaderDescriptor>(desc));
		return shaderHandle;
	}
	void VulkanResourceManager::RecompileShader(Handle<Shader> handle, const ShaderDescriptor&& desc)
	{
		VulkanShader shader = GetShader(handle);
		shader.Recompile(std::forward<const ShaderDescriptor>(desc), true);
	}
	void VulkanResourceManager::DeleteShader(Handle<Shader> handle)
	{
		if (!m_ShaderSplitPool.IsAlive(handle))
		{
			m_ShaderSplitPool.MarkClosed(handle);

			m_DeletionQueue.Push(Renderer::Instance->GetFrameNumber(), [=, this]()
			{
				VulkanShader shader = GetShader(handle);
				if (shader.IsValid())
				{
					shader.Destroy();
					m_ShaderSplitPool.Remove(handle);
				}
			});
		}
	}
	uint64_t VulkanResourceManager::GetOrAddShaderVariant(Handle<Shader> handle, const ShaderDescriptor::RenderPipeline::PackedVariant& variantDesc)
	{
		VulkanShader shader = GetShader(handle);
		return (uint64_t)shader.GetOrCreateVariant(variantDesc);
	}
	void VulkanResourceManager::SetShaderGlobalBindGroup(Handle<Shader> handle, Handle<BindGroup> bindGroupHandle)
	{
		VulkanShaderHot* shader = GetShaderHot(handle);

		if (shader != nullptr)
		{
			shader->ShaderBindGroup = bindGroupHandle;
		}
	}
	Handle<BindGroup> VulkanResourceManager::GetShaderGlobalBindGroup(Handle<Shader> handle)
	{
		VulkanShaderHot* shader = GetShaderHot(handle);

		if (shader != nullptr)
		{
			return shader->ShaderBindGroup.Get();
		}

		return Renderer::Instance->GetEmptyBindings();
	}
	VulkanShader VulkanResourceManager::GetShader(Handle<Shader> handle) const
	{
		VulkanShader shader;
		if (m_ShaderSplitPool.Get(handle, &shader.Hot, &shader.Cold))
		{
			return shader;
		}

		return {};
	}
	VulkanShaderHot* VulkanResourceManager::GetShaderHot(Handle<Shader> handle) const
	{
		return m_ShaderSplitPool.GetHot(handle);
	}
	VulkanShaderCold* VulkanResourceManager::GetShaderCold(Handle<Shader> handle) const
	{
		return m_ShaderSplitPool.GetCold(handle);
	}

	// BindGroups
	Handle<BindGroup> VulkanResourceManager::CreateBindGroup(const BindGroupDescriptor&& desc)
	{
		// Caching mechanism so that materials with the same resources, use the same bind group.
		uint16_t index = 0;
		uint64_t descriptorHash = ResourceManager::Instance->GetBindGroupHash(desc);

		for (const auto& bindGroup : m_BindGroupSplitPool.GetDataColdPool())
		{
			if (descriptorHash == bindGroup.Hash && bindGroup.DebugName != nullptr)
			{
				Handle<BindGroup> bindGroupHandle = m_BindGroupSplitPool.GetHandleFromIndex(index);

				if (!m_BindGroupSplitPool.IsClosing(bindGroupHandle))
				{
					return bindGroupHandle;
				}
			}

			index++;
		}

		VulkanBindGroup bindgroup;
		Handle<BindGroup> bg = m_BindGroupSplitPool.Insert(&bindgroup.Hot, &bindgroup.Cold);
		bindgroup.Initialize(bg, std::forward<const BindGroupDescriptor>(desc));

		return bg;
	}
	void VulkanResourceManager::DeleteBindGroup(Handle<BindGroup> handle)
	{
		if (!m_BindGroupSplitPool.IsAlive(handle))
		{
			// From now on IsClosing(handle) is true, so CreateBindGroup's cache
			// lookup skips this slot during the deletion delay.
			m_BindGroupSplitPool.MarkClosed(handle);

			m_DeletionQueue.Push(Renderer::Instance->GetFrameNumber(), [=, this]()
			{
				VulkanBindGroupCold* bindGroupCold = GetBindGroupCold(handle);
				if (bindGroupCold != nullptr)
				{
					bindGroupCold->Destroy();
					m_BindGroupSplitPool.Remove(handle);
				}
			});
		}
	}
	void VulkanResourceManager::UpdateBindGroup(Handle<BindGroup> handle)
	{
		VulkanBindGroup bindGroup = GetBindGroup(handle);
		bindGroup.Update(handle);
	}
	uint64_t VulkanResourceManager::GetBindGroupHash(Handle<BindGroup> handle)
	{
		VulkanBindGroupCold* bindGroup = GetBindGroupCold(handle);
		if (bindGroup != nullptr)
		{
			return bindGroup->Hash;
		}

		return 0;
	}
	VulkanBindGroup VulkanResourceManager::GetBindGroup(Handle<BindGroup> handle) const
	{
		VulkanBindGroup bindGroup;
		if (m_BindGroupSplitPool.Get(handle, &bindGroup.Hot, &bindGroup.Cold))
		{
			return bindGroup;
		}

		return {};
	}
	VulkanBindGroupHot* VulkanResourceManager::GetBindGroupHot(Handle<BindGroup> handle) const
	{
		return m_BindGroupSplitPool.GetHot(handle);
	}
	VulkanBindGroupCold* VulkanResourceManager::GetBindGroupCold(Handle<BindGroup> handle) const
	{
		return m_BindGroupSplitPool.GetCold(handle);
	}

	// BindGroupsLayouts
	Handle<BindGroupLayout> VulkanResourceManager::CreateBindGroupLayout(const BindGroupLayoutDescriptor&& desc)
	{
		// Caching mechanism so that bind groups and shaders with the same layout, use the same bind group layout object.
		uint16_t index = 0;
		uint64_t layoutHash = ResourceManager::Instance->GetBindGroupLayoutHash(desc);

		for (const auto& bindGroupLayout : m_BindGroupLayoutPool.GetDataPool())
		{
			if (layoutHash == bindGroupLayout.Hash && bindGroupLayout.DebugName != nullptr)
			{
				Handle<BindGroupLayout> bindGroupLayoutHandle = m_BindGroupLayoutPool.GetHandleFromIndex(index);

				if (!m_BindGroupLayoutPool.IsClosing(bindGroupLayoutHandle))
				{
					return bindGroupLayoutHandle;
				}
			}

			index++;
		}

		return m_BindGroupLayoutPool.Insert(std::forward<const BindGroupLayoutDescriptor>(desc));
	}
	void VulkanResourceManager::DeleteBindGroupLayout(Handle<BindGroupLayout> handle)
	{
		if (!m_BindGroupLayoutPool.IsAlive(handle))
		{
			// From now on IsClosing(handle) is true, so CreateBindGroupLayout's cache
			// lookup skips this slot during the deletion delay.
			m_BindGroupLayoutPool.MarkClosed(handle);

			m_DeletionQueue.Push(Renderer::Instance->GetFrameNumber(), [=, this]()
			{
				VulkanBindGroupLayout* bindGroupLayout = GetBindGroupLayout(handle);
				if (bindGroupLayout != nullptr)
				{
					bindGroupLayout->Destroy();
					m_BindGroupLayoutPool.Remove(handle);
				}
			});
		}
	}
	uint64_t VulkanResourceManager::GetBindGroupLayoutHash(Handle<BindGroupLayout> handle)
	{
		VulkanBindGroupLayout* bindGroupLayout = GetBindGroupLayout(handle);
		if (bindGroupLayout != nullptr)
		{
			return bindGroupLayout->Hash;
		}

		return 0;
	}
	VulkanBindGroupLayout* VulkanResourceManager::GetBindGroupLayout(Handle<BindGroupLayout> handle) const
	{
		return m_BindGroupLayoutPool.Get(handle);
	}
	
	// RenderPass
	Handle<RenderPass> VulkanResourceManager::CreateRenderPass(const RenderPassDescriptor&& desc)
	{
		return m_RenderPassPool.Insert(std::forward<const RenderPassDescriptor>(desc));
	}
	void VulkanResourceManager::DeleteRenderPass(Handle<RenderPass> handle)
	{
		m_DeletionQueue.Push(Renderer::Instance->GetFrameNumber(), [=, this]()
		{
			VulkanRenderPass* renderPass = GetRenderPass(handle);
			if (renderPass != nullptr)
			{
				renderPass->Destroy();
				m_RenderPassPool.Remove(handle);
			}
		});
	}
    void VulkanResourceManager::RecreateRenderPassFrameBuffer(Handle<RenderPass> handle, const FrameBufferDescriptor&& desc)
    {
        VulkanRenderPass* rp = GetRenderPass(handle);

        if (rp != nullptr)
        {
            rp->CreateFrameBuffer(std::forward<const FrameBufferDescriptor>(desc));
        }
    }
	VulkanRenderPass* VulkanResourceManager::GetRenderPass(Handle<RenderPass> handle) const
	{
		return m_RenderPassPool.Get(handle);
	}

	// RenderPassLayouts
	Handle<RenderPassLayout> VulkanResourceManager::CreateRenderPassLayout(const RenderPassLayoutDescriptor&& desc)
	{
		return m_RenderPassLayoutPool.Insert(std::forward<const RenderPassLayoutDescriptor>(desc));
	}
	void VulkanResourceManager::DeleteRenderPassLayout(Handle<RenderPassLayout> handle)
	{
		m_DeletionQueue.Push(Renderer::Instance->GetFrameNumber(), [=, this]()
		{
			m_RenderPassLayoutPool.Remove(handle);
		});
	}
	VulkanRenderPassLayout* VulkanResourceManager::GetRenderPassLayout(Handle<RenderPassLayout> handle) const
	{
		return m_RenderPassLayoutPool.Get(handle);
	}

	void VulkanResourceManager::Acquire(uint32_t packedHandle, ResourceType resourceType)
	{
		if (resourceType == ResourceType::BindGroup)
		{
			Handle<BindGroup> handle = Handle<BindGroup>::UnPack(packedHandle);
			m_BindGroupSplitPool.Acquire(handle);
		}
		else if (resourceType == ResourceType::BindGroupLayout)
		{
			Handle<BindGroupLayout> handle = Handle<BindGroupLayout>::UnPack(packedHandle);
			m_BindGroupLayoutPool.Acquire(handle);
		}
		else if (resourceType == ResourceType::Buffer)
		{
			Handle<Buffer> handle = Handle<Buffer>::UnPack(packedHandle);
			m_BufferSplitPool.Acquire(handle);
		}
		else if (resourceType == ResourceType::Shader)
		{
			Handle<Shader> handle = Handle<Shader>::UnPack(packedHandle);
			m_ShaderSplitPool.Acquire(handle);
		}
		else if (resourceType == ResourceType::Texture)
		{
			Handle<Texture> handle = Handle<Texture>::UnPack(packedHandle);
			m_TexturePool.Acquire(handle);
		}

		ResourceManager::Acquire(packedHandle, resourceType);
	}
	bool VulkanResourceManager::Release(uint32_t packedHandle, ResourceType resourceType)
	{
		if (resourceType == ResourceType::BindGroup)
		{
			Handle<BindGroup> handle = Handle<BindGroup>::UnPack(packedHandle);

			if (m_BindGroupSplitPool.Release(handle))
			{
				DeleteBindGroup(handle);
				return true;
			}
		}
		else if (resourceType == ResourceType::BindGroupLayout)
		{
			Handle<BindGroupLayout> handle = Handle<BindGroupLayout>::UnPack(packedHandle);

			if (m_BindGroupLayoutPool.Release(handle))
			{
				DeleteBindGroupLayout(handle);
				return true;
			}
		}
		else if (resourceType == ResourceType::Buffer)
		{
			Handle<Buffer> handle = Handle<Buffer>::UnPack(packedHandle);

			if (m_BufferSplitPool.Release(handle))
			{
				DeleteBuffer(handle);
				return true;
			}
		}
		else if (resourceType == ResourceType::Shader)
		{
			Handle<Shader> handle = Handle<Shader>::UnPack(packedHandle);

			if (m_ShaderSplitPool.Release(handle))
			{
				DeleteShader(handle);
				return true;
			}
		}
		else if (resourceType == ResourceType::Texture)
		{
			Handle<Texture> handle = Handle<Texture>::UnPack(packedHandle);

			if (m_TexturePool.Release(handle))
			{
				DeleteTexture(handle);
				return true;
			}
		}

		return ResourceManager::Release(packedHandle, resourceType);
	}
	bool VulkanResourceManager::IsAlive(uint32_t packedHandle, ResourceType resourceType)
	{
		if (resourceType == ResourceType::BindGroup)
		{
			Handle<BindGroup> handle = Handle<BindGroup>::UnPack(packedHandle);

			return m_BindGroupSplitPool.IsAlive(handle);
		}
		else if (resourceType == ResourceType::BindGroupLayout)
		{
			Handle<BindGroupLayout> handle = Handle<BindGroupLayout>::UnPack(packedHandle);

			return m_BindGroupLayoutPool.IsAlive(handle);
		}
		else if (resourceType == ResourceType::Buffer)
		{
			Handle<Buffer> handle = Handle<Buffer>::UnPack(packedHandle);

			return m_BufferSplitPool.IsAlive(handle);
		}
		else if (resourceType == ResourceType::Shader)
		{
			Handle<Shader> handle = Handle<Shader>::UnPack(packedHandle);

			return m_ShaderSplitPool.IsAlive(handle);
		}
		else if (resourceType == ResourceType::Texture)
		{
			Handle<Texture> handle = Handle<Texture>::UnPack(packedHandle);

			return m_TexturePool.IsAlive(handle);
		}

		return ResourceManager::IsAlive(packedHandle, resourceType);
	}
}

