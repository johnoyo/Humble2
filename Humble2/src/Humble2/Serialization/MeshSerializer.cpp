#include "MeshSerializer.h"

#include "Asset/EditorAssetManager.h"
#include "Utilities/YamlUtilities.h"

namespace HBL2
{
	MeshSerializer::MeshSerializer(Handle<Asset> meshAsset)
	{
		m_Context = AssetManager::Instance->GetAssetMetadata(meshAsset);
	}

	MeshSerializer::MeshSerializer(Asset* meshAsset)
	{
		m_Context = meshAsset;
	}

	void MeshSerializer::SerializeWithDefaultMetadata() const
	{
		Asset* asset = m_Context;

		if (asset == nullptr)
		{
			HBL2_CORE_ERROR("Error creating asset metadata file for mesh, invalid asset handle passed.");
			return;
		}

		const auto& assetFilePath = HBL2::Project::GetAssetFileSystemPath(asset->FilePath);
		const auto& workingDirectory = Project::GetAssetDirectory().parent_path().parent_path();
		const auto& path = std::filesystem::exists(assetFilePath) ? assetFilePath : workingDirectory / asset->FilePath;

		if (std::filesystem::exists(path.string() + ".hblmesh"))
		{
			return;
		}

		std::ofstream fout(path.string() + ".hblmesh", std::ios_base::out);

		YAML::Emitter out;
		out << YAML::BeginMap;
		out << YAML::Key << "Mesh" << YAML::Value;
		out << YAML::BeginMap;
		out << YAML::Key << "UUID" << YAML::Value << asset->UUID;
		out << YAML::Key << "PreserveHierachy" << YAML::Value << true;
		out << YAML::Key << "GenerateColliders" << YAML::Value << false;
		out << YAML::Key << "ReimportTexturesOnReload" << YAML::Value << false;
		out << YAML::EndMap;
		out << YAML::EndMap;
		fout << out.c_str();
		fout.close();
	}

	void MeshSerializer::SerializeMetadata(const MeshSettings& settings)
	{
		Asset* asset = m_Context;

		if (asset == nullptr)
		{
			HBL2_CORE_ERROR("Error creating asset metadata file for mesh, invalid asset handle passed.");
			return;
		}

		const auto& assetFilePath = HBL2::Project::GetAssetFileSystemPath(asset->FilePath);
		const auto& workingDirectory = Project::GetAssetDirectory().parent_path().parent_path();
		const auto& path = std::filesystem::exists(assetFilePath) ? assetFilePath : workingDirectory / asset->FilePath;

		std::ofstream fout(path.string() + ".hblmesh", std::ios_base::out);

		YAML::Emitter out;
		out << YAML::BeginMap;
		out << YAML::Key << "Mesh" << YAML::Value;
		out << YAML::BeginMap;
		out << YAML::Key << "UUID" << YAML::Value << asset->UUID;
		out << YAML::Key << "PreserveHierachy" << YAML::Value << settings.PreserveHierachy;
		out << YAML::Key << "GenerateColliders" << YAML::Value << settings.GenerateColliders;
		out << YAML::Key << "ReimportTexturesOnReload" << YAML::Value << settings.ReimportTexturesOnReload;
		out << YAML::EndMap;
		out << YAML::EndMap;
		fout << out.c_str();
		fout.close();
	}

	MeshSettings MeshSerializer::DeserializeMetadata()
	{
		Asset* asset = m_Context;

		if (asset == nullptr)
		{
			HBL2_CORE_ERROR("Error creating asset metadata file for mesh, invalid asset handle passed.");
			return {};
		}

		const std::filesystem::path& filePath = HBL2::Project::GetAssetFileSystemPath(asset->FilePath).string() + ".hblmesh";

		MeshSettings settings = {};

		if (!std::filesystem::exists(filePath))
		{
			return settings;
		}

		YAML::Node data = YAML::LoadFile(filePath.string());

		YAML::Node meshNode = data["Mesh"];

		if (!meshNode)
		{
			return settings;
		}

		if (meshNode["PreserveHierachy"])
		{
			settings.PreserveHierachy = meshNode["PreserveHierachy"].as<bool>();
		}

		if (meshNode["GenerateColliders"])
		{
			settings.GenerateColliders = meshNode["GenerateColliders"].as<bool>();
		}

		if (meshNode["ReimportTexturesOnReload"])
		{
			settings.ReimportTexturesOnReload = meshNode["ReimportTexturesOnReload"].as<bool>();
		}

		return settings;
	}
}
