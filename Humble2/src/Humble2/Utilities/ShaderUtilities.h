#pragma once

#include "Base.h"
#include "ShaderReflectionTypes.h"

#include "Renderer/Renderer.h"
#include "Renderer/Enums.h"

#include "Asset/AssetManager.h"

#include <fstream>
#include <filesystem>
#include <iostream>
#include <unordered_map>

namespace HBL2
{
	enum class HBL2_API BuiltInShader
	{
		INVALID = 0,
		PRESENT,
		UNLIT,
		BLINN_PHONG,
		PBR,
	};

	struct HBL2_API CompilationResultData
	{
		struct ShaderCode
		{
			uint8_t* ptr = nullptr;
			size_t size = 0;

			Span<const uint8_t> AsSpan() const
			{
				return { ptr, size };
			}
		};

		ShaderCode vertexShaderCode;
		ShaderCode fragmentShaderCode;
		ShaderCode computeShaderCode;

		bool IsValid() const
		{
			return (vertexShaderCode.ptr != nullptr && fragmentShaderCode.ptr) || computeShaderCode.ptr != nullptr;
		}
	};

	struct HBL2_API MaterialDataDescriptor
	{
		Handle<Asset> ShaderAssetHandle;

		ShaderDescriptor::RenderPipeline::PackedVariant VariantHash{};

		ShaderReflectionData* ReflectionData;
		Span<const std::vector<uint8_t>> Buffers;
		Span<const uint32_t> TextureAssets;
	};

	struct HBL2_API ShaderDataDescriptor
	{
		ShaderReflectionData* ReflectionData;
		Span<const std::vector<uint8_t>> Buffers;
		Span<const uint32_t> TextureAssets;
	};

	class HBL2_API ShaderUtilities
	{
	public:
		ShaderUtilities(const ShaderUtilities&) = delete;

		static ShaderUtilities& Get();

		static void Initialize();
		static void Shutdown();

		std::string ReadFile(const std::string& filepath);
		CompilationResultData Compile(const std::string& shaderFilePath, ShaderReflectionData* outReflectionData, bool attachLightingModules, bool forceRecompile = false);
		bool Reflect(const std::string& shaderFilePath, ShaderReflectionData* outReflectionData, bool attachLightingModules);

		void LoadBuiltInMaterials();
		void DeleteBuiltInMaterials();

		void CreateMaterialMetadataFile(Handle<Asset> handle, uint32_t materialType, bool autoImported = false);
		void CreateMaterialAssetFile(Handle<Asset> handle, const MaterialDataDescriptor&& desc);
		void UpdateMaterialShaderResourceAssetFile(Handle<Asset> handle, Handle<Asset> shaderAssetHandle);

		Handle<Asset> LitMaterialAsset;
		Handle<Asset> UnlitMaterialAsset;

	private:
		ShaderUtilities();

        std::filesystem::path GetCacheDirectory(GraphicsAPI target, RendererType rendererType);
		void CreateCacheDirectoryIfNeeded(GraphicsAPI target, RendererType rendererType);

		bool IsVertexStage(int64_t entryPointIndex, int32_t entryPointCount);
		bool IsFragmentStage(int64_t entryPointIndex, int32_t entryPointCount);
		bool IsComputeStage(int64_t entryPointIndex, int32_t entryPointCount);

	private:
		PoolReservation* m_Reservation = nullptr;
		Arena m_Arena;

		static ShaderUtilities* s_Instance;
	};
}
