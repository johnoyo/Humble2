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

	class HBL2_API MaterialSerializer
	{
	public:
		MaterialSerializer(Handle<Asset> materialAsset);

		void SerializeMetadata(uint32_t materialType, bool autoImported = false);
		void Serialize(const MaterialDataDescriptor2&& desc);
		void SerializeShaderResourceAsset(Handle<Asset> shaderAssetHandle);

	private:
		Handle<Asset> m_Context;
	};
}