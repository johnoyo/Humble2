#include "RuntimePrefabSerializer.h"

#include "Resources/ResourceManager.h"
#include "Scene/RuntimeEntitySerializer.h"
#include "Script/BuildEngine.h"

namespace HBL2
{
	RuntimePrefabSerializer::RuntimePrefabSerializer(Prefab* prefab)
		: m_Context(prefab)
	{

	}

	void RuntimePrefabSerializer::Serialize(FileStreamWriter& stream)
	{
		// Retrieve prefabs' sub-scene.
		Handle<Scene> prefabSubSceneHandle = m_Context->GetSubSceneHandle();
		Scene* prefabSubScene = ResourceManager::Instance->GetScene(prefabSubSceneHandle);

		// Get prefabs' base entity.
		Entity baseEntity = prefabSubScene->FindEntityByUUID(m_Context->GetDescriptor().baseEntityUUID);

		// Serialize user component UUIDs.
		std::vector<UUID> componentUUIDs;
		const Span<const Handle<Asset>>& assetHandles = AssetManager::Instance->GetRegisteredAssets();

		for (auto handle : assetHandles)
		{
			Asset* asset = AssetManager::Instance->GetAssetMetadata(handle);

			if (asset->Type == AssetType::Script)
			{
				Script* script = ResourceManager::Instance->GetScript(Handle<Script>::UnPack(asset->Indentifier));

				if (script != nullptr)
				{
					if (script->Type == ScriptType::COMPONENT)
					{
						componentUUIDs.push_back(asset->UUID);
					}
				}
			}
		}

		stream.WriteSpan<UUID>(componentUUIDs);

		// Serialize dummy entity count.
		uint64_t indexPos = stream.GetStreamPosition();
		uint32_t prefabEntityCount = 0;
		stream.WriteRaw(prefabEntityCount);

		SerializePrefab(prefabSubScene, baseEntity, stream, prefabEntityCount);

		// Save the end position to reset after patch.
		uint64_t endPos = stream.GetStreamPosition();

		// Reset cursor position.
		stream.SetStreamPosition(indexPos);

		// Write actual entity count.
		stream.WriteRaw<uint32_t>(prefabEntityCount);

		// Set again the cursor at the end position.
		stream.SetStreamPosition(endPos);
	}

	bool RuntimePrefabSerializer::Deserialize(FileStreamReader& stream)
	{
		// Retrieve prefabs' sub-scene (it is empty now).
		Handle<Scene> prefabSubSceneHandle = m_Context->GetSubSceneHandle();
		Scene* prefabSubScene = ResourceManager::Instance->GetScene(prefabSubSceneHandle);

		// Deserialize user defined component UUIDs.
		StaticDArray<UUID, 64> componentUUIDs;
		uint32_t componentUUIDCount = 0;
		stream.ReadRaw(componentUUIDCount);
		componentUUIDs.resize(componentUUIDCount);
		stream.ReadSpan<UUID>(componentUUIDs, componentUUIDCount);

		// Register user defined components.
		for (UUID componentUUID : componentUUIDs)
		{
			Handle<Script> componentScriptHandle = AssetManager::Instance->GetAsset<Script>(componentUUID);
			if (componentScriptHandle.IsValid())
			{
				Script* componentScript = ResourceManager::Instance->GetScript(componentScriptHandle);
				BuildEngine::Instance->RegisterComponent(componentScript->Name, prefabSubScene);
				HBL2_CORE_TRACE("Successfully resgistered user component: {0}", componentScript->Name);
			}
			else
			{
				HBL2_CORE_ERROR("Could not load component with UUID: {}", componentUUID);
			}
		}

		// Deserialize the prefab entity count.
		uint32_t prefabEntityCount;
		stream.ReadRaw(prefabEntityCount);

		// Deserialize the prefab entities in the sub-scene.
		for (uint32_t i = 0; i < prefabEntityCount; i++)
		{
			RuntimeEntitySerializer entitySerializer(prefabSubScene);
			entitySerializer.Deserialize(stream);
		}

		return false;
	}

	void RuntimePrefabSerializer::SerializePrefab(Scene* ctx, Entity entity, FileStreamWriter& stream, uint32_t& prefabEntityCount)
	{
		// Check if the entity does not have the prefab entity component.
		if (!ctx->HasComponent<Component::PrefabEntity>(entity))
		{
			HBL2_CORE_ERROR("Error when serializing prefab, it does not have the PrefabEntity component!");
			return;
		}

		RuntimeEntitySerializer entitySerializer(ctx, entity);
		entitySerializer.Serialize(stream);

		prefabEntityCount++;

		auto* link = ctx->TryGetComponent<Component::Link>(entity);

		if (link == nullptr)
		{
			return;
		}

		for (auto child : link->Children)
		{
			Entity childEntity = ctx->FindEntityByUUID(child);
			SerializePrefab(ctx, childEntity, stream, prefabEntityCount);
		}
	}
}
