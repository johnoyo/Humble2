#pragma once

#include "Base.h"
#include "Resources/Handle.h"
#include "Resources/Types.h"
#include "Loaders/UFbxLoader.h"
#include "Loaders/FastGltfLoader.h"

#include <filesystem>

namespace HBL2
{
	struct ShaderReflectionData;

	class HBL2_API MeshUtilities
	{
	public:
		MeshUtilities(const MeshUtilities&) = delete;

		static MeshUtilities& Get();

		static void Initialize();
		static void Shutdown();

		Handle<Mesh> Load(const std::filesystem::path& path);
		void Reload(Asset* asset);

		void GetShaderAssetHandleAndReflectionData(Handle<Asset>& shaderAssetHandle, ShaderReflectionData* shaderReflectionData, bool isPBR);

	private:
		MeshUtilities();

		UFbxLoader* m_UFbxLoader = nullptr;
		FastGltfLoader* m_FastGltfLoader = nullptr;

		PoolReservation* m_Reservation = nullptr;
		Arena m_Arena;

		static MeshUtilities* s_Instance;
	};
}
