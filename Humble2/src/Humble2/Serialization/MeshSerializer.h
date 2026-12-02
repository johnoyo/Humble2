#pragma once

#include "Asset/Asset.h"
#include "Resources/Handle.h"
#include "Resources/TypeDescriptors.h"

namespace HBL2
{
	struct MeshSettings
	{
		bool PreserveHierachy = true;
		bool GenerateColliders = false;
		bool ReimportTexturesOnReload = false;
	};

	class HBL2_API MeshSerializer
	{
	public:
		MeshSerializer(Handle<Asset> meshAsset);
		MeshSerializer(Asset* meshAsset);

		void SerializeWithDefaultMetadata() const;
		void SerializeMetadata(const MeshSettings& settings);
		MeshSettings DeserializeMetadata();

	private:
		Asset* m_Context;
	};
}