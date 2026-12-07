#pragma once

#include "Prefab.h"
#include "Serialization/FileStreamWriter.h"
#include "Serialization/FileStreamReader.h"

namespace HBL2
{
	class RuntimePrefabSerializer
	{
	public:
		RuntimePrefabSerializer(Prefab* prefab);

		void Serialize(FileStreamWriter& stream);
		bool Deserialize(FileStreamReader& stream);

	private:
		void SerializePrefab(Scene* ctx, Entity entity, FileStreamWriter& stream, uint32_t& prefabEntityCount);

	private:
		Prefab* m_Context = nullptr;
	};
}
