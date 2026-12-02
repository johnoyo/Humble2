#pragma once

#include "Asset/Asset.h"
#include "Resources/Handle.h"
#include "Resources/TypeDescriptors.h"
#include "Utilities/ShaderReflectionTypes.h"

namespace HBL2
{
	struct HBL2_API MaterialDataDescriptor2
	{
		Handle<Asset> ShaderAssetHandle;

		ShaderDescriptor::RenderPipeline::PackedVariant VariantHash{};

		ShaderReflectionData* ReflectionData;
		Span<const std::vector<uint8_t>> Buffers;
		Span<const uint32_t> TextureAssets;
	};

	struct HBL2_API ShaderDataDescriptor2
	{
		ShaderReflectionData* ReflectionData;
		Span<const std::vector<uint8_t>> Buffers;
		Span<const uint32_t> TextureAssets;
	};

	class HBL2_API ShaderSerializer
	{
	public:
		ShaderSerializer(Handle<Asset> shaderAsset);

		void SerializeWithDefaultMetadata(uint32_t shaderType);
		void SerializeBindGroupResources(const ShaderDataDescriptor2&& desc);
		void SerializeNewVariant(const ShaderDescriptor::RenderPipeline::PackedVariant& newVariant);

	private:
		Handle<Asset> m_Context;
	};
}