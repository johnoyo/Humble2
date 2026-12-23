#pragma once

#include "FileStreamWriter.h"

#include "Asset/Asset.h"
#include "Scene/Scene.h"
#include "Prefab/Prefab.h"
#include "Resources/Handle.h"
#include "Resources/TypeDescriptors.h"
#include "Utilities/Collections/StaticDArray.h"
#include "Utilities/Collections/FixedArray.h"
#include "Utilities/Collections/FixedHashMap.h"

#include <cstdint>

namespace HBL2
{
	using packed_size = ShaderDescriptor::RenderPipeline::packed_size;

	struct AssetPack
	{
		static constexpr uint32_t CurrentVersion = 0;

		struct AssetInfo
		{
			uint64_t PackedOffset = 0;
			uint64_t PackedSize = 0;
			uint16_t Type = 0;
			uint8_t BuiltInAssetType = 0;
			bool Pinned = 0;
		};

		struct FileHeader
		{
			const char Header[5] = { 'H', 'B', 'L', 'A', 'P' };
			uint32_t Version = CurrentVersion;
			uint64_t BuildVersion = 0;
		};

		FileHeader Header;
		FixedHashMap<UUID, AssetInfo> Assets;

		bool Serialize(Handle<Asset> assetHandle, FileStreamWriter& stream);

	private:
		bool SerializeTexture(Asset* asset, FileStreamWriter& stream);
		bool SerializeShader(Asset* asset, FileStreamWriter& stream);
		bool SerializeMaterial(Asset* asset, FileStreamWriter& stream);
		bool SerializeMesh(Asset* asset, FileStreamWriter& stream);
		bool SerializeScene(Asset* asset, FileStreamWriter& stream);
		bool SerializePrefab(Asset* asset, FileStreamWriter& stream);
		bool SerializeScript(Asset* asset, FileStreamWriter& stream);
		bool SerializeSound(Asset* asset, FileStreamWriter& stream);
	};

	namespace AssetPackFormat
	{
		struct BindGroupLayoutDescriptor
		{
			struct TextureBinding
			{
				uint32_t slot = 0;
				BitFlags<ShaderStage> visibility = { ShaderStage::VERTEX };
				TextureBindingType type = TextureBindingType::COMBINED_IMAGE_SAMPLER;
			};
			StaticDArray<TextureBinding, 8> textureBindings;

			struct BufferBinding
			{
				uint32_t slot = 0;
				BitFlags<ShaderStage> visibility = { ShaderStage::VERTEX };
				BufferBindingType type = BufferBindingType::UNIFORM;
			};

			StaticDArray<BufferBinding, 8> bufferBindings;
		};

		struct Shader
		{
			static constexpr uint32_t CurrentVersion = 0;

			struct Metadata
			{
				struct BindGroupDescriptor
				{
					struct TextureEntry
					{
						UUID texture;
					};

					StaticDArray<TextureEntry, 8> textures;
					struct BufferEntry
					{
						BufferDescriptor buffer;
						uint32_t byteOffset = 0;
						uint32_t range = 0;
					};
					StaticDArray<BufferEntry, 8> buffers;
				};

				ShaderType ShaderType = ShaderType::NONE;
				StaticDArray<ShaderDescriptor::RenderPipeline::PackedVariant, 16> ShaderVariants;
				StaticDArray<ShaderDescriptor::RenderPipeline::VertexBufferBinding, 2> VertexBufferBindings;
				StaticDArray<BindGroupLayoutDescriptor, 4> BindGroupLayoutDescriptors;
				BindGroupDescriptor ShaderBindGroupDescriptor;
				StaticDArray<StaticDArray<ShaderConstant, 8>, 16> SpecializationConstantsPerVariant;
				ByteSpan VertexShaderCode;
				ByteSpan FragmentShaderCode;
				ByteSpan ComputeShaderCode;
                glm::u16vec3 ThreadsPerThreadGroup;
			};

			struct FileHeader
			{
				const char HEADER[5] = { 'H','B','L','S','D' };
				uint32_t Version = CurrentVersion;
			};

			FileHeader Header;
			Metadata Data;
		};

		struct Material
		{
			static constexpr uint32_t CurrentVersion = 0;

			struct Metadata
			{
				struct BindGroupDescriptor
				{
					BindGroupLayoutDescriptor layout;

					struct TextureEntry
					{
						UUID texture;
					};

					StaticDArray<TextureEntry, 8> textures;
					struct BufferEntry
					{
						BufferDescriptor buffer;
						uint32_t byteOffset = 0;
						uint32_t range = 0;
					};
					StaticDArray<BufferEntry, 8> buffers;
				};

				uint32_t Type;
				UUID ShaderUUID;
				BindGroupDescriptor MaterialBindGroupDescriptor;
				packed_size MaterialVariantHash;
			};

			struct FileHeader
			{
				const char HEADER[5] = { 'H','B','L','M','T' };
				uint32_t Version = CurrentVersion;
			};

			FileHeader Header;
			Metadata Data;
		};

		struct Mesh
		{
			static constexpr uint32_t CurrentVersion = 0;

			enum class MeshFlags : uint32_t
			{
				IsSkinned = 1,
			};

			struct Metadata
			{
				struct SubMeshDescriptor
				{
					uint32_t indexOffset;
					uint32_t indexCount;
					uint32_t vertexOffset;
					uint32_t vertexCount;
					glm::vec3 minVertex;
					glm::vec3 maxVertex;
				};

				struct MeshDescriptor
				{
					FixedArray<SubMeshDescriptor> subMeshes;
					BufferDescriptor indexBuffer;
					BufferDescriptor vertexBuffer;
					BufferDescriptor skinBuffer;
					MeshPartDescriptor::LocalTransform importedLocalTransform;
				};

				BitFlags<MeshFlags> Flags;
				FixedArray<MeshDescriptor> MeshDescriptors;
				SkeletonDescriptor Skeleton;
				FixedArray<AnimationClipDescriptor> AnimationClipDescriptors;
			};

			struct FileHeader
			{
				const char HEADER[5] = { 'H','B','L','M','S' };
				uint32_t Version = CurrentVersion;
			};

			FileHeader Header;
			Metadata Data;
		};

		struct Scene
		{
			static constexpr uint32_t CurrentVersion = 0;

			struct Metadata
			{
				SceneDescriptor Descriptor;
			};

			struct FileHeader
			{
				const char HEADER[5] = { 'H','B','L','S','C' };
				uint32_t Version = CurrentVersion;
			};

			FileHeader Header;
			Metadata Data;
		};

		struct Prefab
		{
			static constexpr uint32_t CurrentVersion = 0;

			struct Metadata
			{
				PrefabDescriptor Descriptor;
			};

			struct FileHeader
			{
				const char HEADER[5] = { 'H','B','L','P','F' };
				uint32_t Version = CurrentVersion;
			};

			FileHeader Header;
			Metadata Data;
		};
	}
}
