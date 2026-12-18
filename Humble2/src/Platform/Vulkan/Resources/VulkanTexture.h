#pragma once

#include "Base.h"
#include "Resources/TypeDescriptors.h"

#include "VulkanBindGroup.h"

#include "Platform/Vulkan/VulkanDevice.h"
#include "Platform/Vulkan/VulkanRenderer.h"

#include "Platform/Vulkan/VulkanCommon.h"

namespace HBL2
{
	struct VulkanTexture
	{
		VulkanTexture() = default;
		VulkanTexture(const TextureDescriptor&& desc);

		void Reimport(const TextureDescriptor&& desc, bool destroyOld);
		void Update(const Span<const std::byte>& bytes);
		void CopyToHostBuffer(ByteSpan& outBuffer);
		void ChangeTextureView(const TextureViewDescriptor&& desc);
		void TransitionLayout(VulkanCommandBuffer* commandBuffer, TextureLayout currentLayout, TextureLayout newLayout);
		void Destroy();

		const char* DebugName = "";
		VkImage Image = VK_NULL_HANDLE;
		VkImageView ImageView = VK_NULL_HANDLE;
		VmaAllocation Allocation = VK_NULL_HANDLE;
		VkSampler Sampler = VK_NULL_HANDLE;
		VkExtent3D Extent{};
		VkImageLayout ImageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
		TextureType ImageType = TextureType::D2;
		uint32_t LayerCount = 0;

		VkImageAspectFlags Aspect = 0;

	private:
		void CreateStagingBuffer(VulkanRenderer* renderer, VkBuffer* stagingBuffer, VmaAllocation* stagingBufferAllocation, bool readback = false);
		void CopyBufferToTexture(VulkanRenderer* renderer, VkBuffer stagingBuffer);
		void CopyTextureToBuffer(VulkanRenderer* renderer, VkBuffer stagingBuffer);

		friend class RefCountedPool<VulkanTexture, Texture>; // This is required for a hack to create the swapchain images in the VulkanRenderer
		VulkanTexture(const VulkanTexture&& other) noexcept;
        
	private:
		BlockFormatInfo m_BlockInfo{};
	};
}
