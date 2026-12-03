#pragma once

#include "Renderer/Enums.h"
#include "Handle.h"
#include "BaseTypeDefinitions.h"
#include "Asset/Asset.h"

#include "Animation/AnimationClip.h"
#include "Animation/AnimationSkeleton.h"

#include "Utilities/Collections/Span.h"
#include "Utilities/Collections/BitFlags.h"

#include <glm/glm.hpp>

#include <vector>
#include <initializer_list>

namespace HBL2
{
	struct Material;

	struct TextureDescriptor
	{
		const char* debugName;
		glm::u32vec3 dimensions;
		uint32_t mips = 1;
        Format format = Format::RGBA8_RGB;
		Format internalFormat = Format::RGBA8_RGB;
		BitFlags<TextureUsage> usage = TextureUsage::TEXTURE_BINDING;
		TextureType type = TextureType::D2;
		TextureAspect aspect = TextureAspect::COLOR;
		uint32_t layerCount = 1;

		struct Sampler
		{
			TextureFilter filter = TextureFilter::NEAREST;
			Compare compare = Compare::LESS_OR_EQUAL;
			Wrap wrap = Wrap::REPEAT;
			bool compareEnable = false;
		};

		bool createSampler = true;
		Sampler sampler;
		TextureLayout initialLayout = TextureLayout::SHADER_READ_ONLY;
		void* initialData = nullptr;
        
        bool dynamicTextureView = false;
        bool bindSampler = true;
    };

    struct TextureViewDescriptor
    {
        TextureType type = TextureType::D2;
        Format format = Format::RGBA8_RGB;
        TextureAspect aspect = TextureAspect::COLOR;
        uint32_t layerCount = 1;
        bool bindSampler = true;
	};

    struct BlockFormatInfo
    {
        uint32_t blockWidth = 0;
        uint32_t blockHeight = 0;
        uint32_t bytesPerBlock = 0;
    };

	struct BufferDescriptor
	{
		const char* debugName;
		BitFlags<BufferUsage> usage = BufferUsage::UNIFORM;
		MemoryUsage memoryUsage = MemoryUsage::CPU_GPU;
		uint32_t byteSize = 0;
		void* initialData = nullptr;
	};

	struct BindGroupLayoutDescriptor
	{
		const char* debugName;
		struct TextureBinding
		{
			uint32_t slot = 0;
			BitFlags<ShaderStage> visibility = { ShaderStage::VERTEX };
			TextureBindingType type = TextureBindingType::COMBINED_IMAGE_SAMPLER;
		};
		Span<const TextureBinding> textureBindings;

		struct BufferBinding
		{
			uint32_t slot = 0;
			BitFlags<ShaderStage> visibility = { ShaderStage::VERTEX };
			BufferBindingType type = BufferBindingType::UNIFORM;
		};
		Span<const BufferBinding> bufferBindings;

		bool createdFromReflection = false;
	};

	struct BindGroupDescriptor
	{
		const char* debugName;
		Handle<BindGroupLayout> layout;

		struct TextureEntry
		{
			Handle<Texture> texture;
			TextureLayout desiredLayout = TextureLayout::UNDEFINED;
		};
		Span<const TextureEntry> textures;
		struct BufferEntry
		{
			Handle<Buffer> buffer;
			uint32_t byteOffset = 0;
			uint32_t range = 0;
		};
		Span<const BufferEntry> buffers;
	};

	enum class ShaderConstantType : uint16_t
	{
		Bool,
		Int,
		UInt,
		Float
	};

	struct ShaderConstant
	{
		ShaderConstantType type;
		BitFlags<ShaderStage> stage;

		union
		{
			bool b;
			int32_t i;
			uint32_t u;
			float f;
		} value;
	};

	inline ShaderConstant ShaderConstantBool(BitFlags<ShaderStage> stage, bool v)
	{
		ShaderConstant c{};
		c.type = ShaderConstantType::Bool;
		c.stage = stage;
		c.value.b = v;
		return c;
	}

	struct ShaderDescriptor
	{
		const char* debugName;
		ShaderKind type = ShaderKind::RASTERIZATION;
		struct ShaderStage
		{
			Span<const uint8_t> code;
			const char* entryPoint;
		};
		ShaderStage VS;
		ShaderStage FS;
		ShaderStage CS;
		std::initializer_list<Handle<BindGroupLayout>> bindGroups;
		struct RenderPipeline
		{
			struct VertexBufferBinding
			{
				struct Attribute
				{
					uint32_t byteOffset = 0;
					VertexFormat format = VertexFormat::FLOAT32;
				};

				uint32_t bufferBinding = 0;
				uint32_t byteStride = 12;
				std::vector<Attribute> attributes;
			};

			struct BlendState
			{
				BlendOperation colorOp = BlendOperation::ADD;
				BlendFactor srcColorFactor = BlendFactor::SRC_ALPHA;
				BlendFactor dstColorFactor = BlendFactor::ONE_MINUS_SRC_ALPHA;
				BlendOperation alphaOp = BlendOperation::ADD;
				BlendFactor srcAlphaFactor = BlendFactor::ONE;
				BlendFactor dstAlphaFactor = BlendFactor::ZERO;
				bool colorOutput = true;
				bool enabled = false;
			};

			struct DepthTest
			{
				bool enabled = true;
				bool writeEnabled = false;
				bool stencilEnabled = true;
				Compare depthTest = Compare::LESS_OR_EQUAL;
			};

			using packed_size = uint64_t;

			struct PackedVariant
			{
				// Raster
				packed_size topology : 3 = (packed_size)Topology::TRIANGLE_LIST;
				packed_size polygonMode : 2 = (packed_size)PolygonMode::FILL;
				packed_size cullMode : 2 = (packed_size)CullMode::BACK;
				packed_size frontFace : 1 = (packed_size)FrontFace::COUNTER_CLOCKWISE;

				// Blend
				packed_size blendEnabled : 1 = 0; // false
				packed_size colorOutput : 1 = 1; // true
				packed_size colorOp : 3 = (packed_size)BlendOperation::ADD;
				packed_size alphaOp : 3 = (packed_size)BlendOperation::ADD;
				packed_size srcColorFactor : 2 = (packed_size)BlendFactor::SRC_ALPHA;
				packed_size dstColorFactor : 2 = (packed_size)BlendFactor::ONE_MINUS_SRC_ALPHA;
				packed_size srcAlphaFactor : 2 = (packed_size)BlendFactor::ONE;
				packed_size dstAlphaFactor : 2 = (packed_size)BlendFactor::ZERO;

				// Depth
				packed_size depthEnabled : 1 = 1; // true
				packed_size depthWrite : 1 = 0; // false
				packed_size stencilEnabled : 1 = 1; // true
				packed_size depthCompare : 3 = (packed_size)Compare::LESS_OR_EQUAL;

				// Shader constants (Only bools are allowed in the PSO)
				packed_size shaderConstantBool0 : 1 = 0;
				packed_size shaderConstantBool1 : 1 = 0;
				packed_size shaderConstantBool2 : 1 = 0;
				packed_size shaderConstantBool3 : 1 = 0;
				packed_size shaderConstantBool4 : 1 = 0;
				packed_size shaderConstantBool5 : 1 = 0;
				packed_size shaderConstantBool6 : 1 = 0;
				packed_size shaderConstantBool7 : 1 = 0;

				packed_size _padding : 26 = 0;

				constexpr uint64_t Key() const noexcept { return std::bit_cast<uint64_t>(*this); }

				static constexpr PackedVariant FromKey(packed_size key) noexcept
				{
					return std::bit_cast<PackedVariant>(key);
				}

				friend constexpr bool operator<(const PackedVariant& a, const PackedVariant& b) noexcept
				{
					return std::bit_cast<uint64_t>(a) < std::bit_cast<uint64_t>(b);
				}

				friend constexpr bool operator<(const PackedVariant& a, const uint64_t& b) noexcept
				{
					return std::bit_cast<uint64_t>(a) < b;
				}

				friend constexpr bool operator==(const PackedVariant& a, const PackedVariant& b) noexcept
				{
					return std::bit_cast<uint64_t>(a) == std::bit_cast<uint64_t>(b);
				}

				friend constexpr bool operator==(const PackedVariant& a, const uint64_t& b) noexcept
				{
					return std::bit_cast<uint64_t>(a) == b;
				}
			};

			static_assert(sizeof(PackedVariant) == sizeof(packed_size));
			static_assert(std::is_trivially_copyable_v<PackedVariant>);

			Span<const VertexBufferBinding> vertexBufferBindings;

			Span<const PackedVariant> variants;
            Span<const Span<const ShaderConstant>> specializationConstantsPerVariant;
        };
        RenderPipeline renderPipeline;
        Handle<RenderPass> renderPass;
        Handle<BindGroup> shaderBindGroup;
        glm::u16vec3 threadsPerThreadGroup = {};
	};

	static inline const ShaderDescriptor::RenderPipeline::PackedVariant g_NullVariant = std::bit_cast<ShaderDescriptor::RenderPipeline::PackedVariant>(uint64_t{ 0 });

    struct FrameBufferDescriptor
    {
        uint32_t width = 0;
        uint32_t height = 0;
        Handle<Texture> depthTarget;
        std::initializer_list<Handle<Texture>> colorTargets;
    };

	struct RenderPassLayoutDescriptor
	{
		const char* debugName;
		Format depthTargetFormat = Format::D32_FLOAT;

		struct SubPass
		{
			bool depthTarget = false;
			uint32_t colorTargets = 0;
		};

		Span<const SubPass> subPasses;
	};

	struct RenderPassDescriptor
	{
		struct ColorTarget
		{
			Format format = Format::BGRA8_UNORM;
			LoadOperation loadOp = LoadOperation::CLEAR;
			StoreOperation storeOp = StoreOperation::STORE;
			TextureLayout prevUsage = TextureLayout::UNDEFINED;
			TextureLayout nextUsage = TextureLayout::UNDEFINED;
			glm::vec4 clearColor = glm::vec4(0.25f, 0.25f, 0.25f, 1.0f);
		};

		struct DepthTarget
		{
			LoadOperation loadOp = LoadOperation::CLEAR;
			StoreOperation storeOp = StoreOperation::STORE;
			LoadOperation stencilLoadOp = LoadOperation::CLEAR;
			StoreOperation stencilStoreOp = StoreOperation::STORE;
			TextureLayout prevUsage = TextureLayout::UNDEFINED;
			TextureLayout nextUsage = TextureLayout::UNDEFINED;
			float clearZ = 1.0f;
			uint32_t clearStencil = 0;
		};

		const char* debugName;
		Handle<RenderPassLayout> layout;
		DepthTarget depthTarget;
		Span<const ColorTarget> colorTargets;
        
        FrameBufferDescriptor frameBufferDesc;
	};

	struct SubMeshDescriptor
	{
		const char* debugName;
		uint32_t indexOffset;
		uint32_t indexCount;
		uint32_t vertexOffset;
		uint32_t vertexCount;
		glm::vec3 minVertex;
		glm::vec3 maxVertex;

		Handle<Asset> embededMaterial;
	};

	struct MeshPartDescriptor
	{
		const char* debugName;
		std::vector<SubMeshDescriptor> subMeshes;
		Handle<Buffer> indexBuffer;
		std::vector<Handle<Buffer>> vertexBuffers;
		Handle<Buffer> skinBuffer;

		struct LocalTransform
		{
			glm::vec3 translation;
			glm::vec3 rotation;
			glm::vec3 scale;
		} importedLocalTransform;
	};

	struct MeshDescriptorEx
	{
		const char* debugName;
		std::vector<MeshPartDescriptor> meshes;

		Handle<Skeleton> skeleton;
		std::vector<Handle<AnimationClip>> animationClips;
	};

	struct MeshDescriptorSettings
	{
		bool recalculateNormals = false;
		bool recalculateBounds = false;
	};

	struct MeshDescriptor
	{
		const char* debugName;
		Span<const float> vertices;
		Span<const uint32_t> indeces;
		MeshDescriptorSettings settings = {};
	};

	struct MaterialDescriptor
	{
		const char* debugName;
		Handle<Asset> shaderAsset;
		Handle<BindGroup> drawBindGroup;
		Handle<BindGroup> materialBindGroup;
	};

	struct MaterialDescriptorAlt
	{
		const char* debugName;
		Handle<Shader> shader;
		Handle<BindGroup> drawBindGroup;
		Handle<BindGroup> materialBindGroup;
	};
}
