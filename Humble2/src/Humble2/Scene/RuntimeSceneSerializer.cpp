#include "RuntimeSceneSerializer.h"

#include "RuntimeEntitySerializer.h"

#include "Scene/ISystem.h"
#include "Script/Script.h"
#include "Script/BuildEngine.h"

namespace HBL2
{
	RuntimeSceneSerializer::RuntimeSceneSerializer(Scene* scene)
		: m_Scene(scene)
	{

	}

	void RuntimeSceneSerializer::Serialize(FileStreamWriter& stream)
	{
		// Get registered systems.
		std::vector<std::string> registeredSystemNames;

		for (ISystem* system : m_Scene->GetSystems())
		{
			if (system != nullptr)
			{
				if (system->GetType() == SystemType::User)
				{
					registeredSystemNames.push_back(system->Name);
				}
			}
		}

		// Get registered components.
		std::vector<std::string> registeredComponentNames;

		Reflect::ForEachRegisteredType([&](const Reflect::TypeEntry& entry)
		{
			registeredComponentNames.emplace_back(BuildEngine::Instance->CleanComponentNameO3(entry.typeName.data()));
		});

		// Retrieve script asset UUIDs.
		std::vector<UUID> componentUUIDs;
		std::vector<UUID> helperScriptUUIDs;
		std::vector<UUID> systemUUIDs;

		const Span<const Handle<Asset>>& assetHandles = AssetManager::Instance->GetRegisteredAssets();

		for (auto handle : assetHandles)
		{
			Asset* asset = AssetManager::Instance->GetAssetMetadata(handle);

			if (asset->Type == AssetType::Script)
			{
				Script* script = ResourceManager::Instance->GetScript(Handle<Script>::UnPack(asset->Indentifier));

				if (script != nullptr)
				{
					if (script->Type == ScriptType::SYSTEM)
					{
						if (std::find(registeredSystemNames.begin(), registeredSystemNames.end(), script->Name) != registeredSystemNames.end())
						{
							systemUUIDs.push_back(asset->UUID);
						}
					}
					else if (script->Type == ScriptType::COMPONENT)
					{
						if (std::find(registeredComponentNames.begin(), registeredComponentNames.end(), script->Name) != registeredComponentNames.end())
						{
							componentUUIDs.push_back(asset->UUID);
						}
					}
					else if (script->Type == ScriptType::HELPER_SCRIPT)
					{
						helperScriptUUIDs.push_back(asset->UUID);
					}
				}
			}
		}

		// Serialize script asset UUIDs.
		stream.WriteSpan<UUID>(systemUUIDs);
		stream.WriteSpan<UUID>(componentUUIDs);
		stream.WriteSpan<UUID>(helperScriptUUIDs);

		uint64_t indexPos = stream.GetStreamPosition();
		uint32_t entityCount = 0;
		stream.WriteRaw(entityCount);

		m_Scene->Entities()
			.ForEach([&](Entity entity)
			{
				if (entity == Entity::Null)
				{
					return;
				}

				if (m_Scene->GetComponent<Component::Tag>(entity).Name != "Hidden")
				{
					RuntimeEntitySerializer entitySerializer(m_Scene, entity);
					entitySerializer.Serialize(stream);

					entityCount++;
				}
			});

		// Save the end position to reset after patch.
		uint64_t endPos = stream.GetStreamPosition();

		// Reset cursor position.
		stream.SetStreamPosition(indexPos);

		// Write component count.
		stream.WriteRaw<uint32_t>(entityCount);

		// Set again the cursor at the end position.
		stream.SetStreamPosition(endPos);
	}

	bool RuntimeSceneSerializer::Deserialize(FileStreamReader& stream)
	{
		StaticDArray<UUID, 64> scriptAssetUUIDs;

		// Deserialize user defined system UUIDs.
		{
			uint32_t systemUUIDCount = 0;
			stream.ReadRaw(systemUUIDCount);
			scriptAssetUUIDs.resize(systemUUIDCount);
			stream.ReadSpan<UUID>(scriptAssetUUIDs, systemUUIDCount);

			// Register user defined systems.
			for (UUID systemUUID : scriptAssetUUIDs)
			{
				Handle<Script> systemScriptHandle = AssetManager::Instance->GetAsset<Script>(systemUUID);
				if (systemScriptHandle.IsValid())
				{
					Script* systemScript = ResourceManager::Instance->GetScript(systemScriptHandle);
					BuildEngine::Instance->RegisterSystem(systemScript->Name, m_Scene);
					HBL2_CORE_TRACE("Successfully resgistered user system: {0}", systemScript->Name);
				}
				else
				{
					HBL2_CORE_ERROR("Could not load system with UUID: {}", systemUUID);
				}
			}
		}

		// Deserialize user defined component UUIDs.
		{
			scriptAssetUUIDs.clear();
			uint32_t componentUUIDCount = 0;
			stream.ReadRaw(componentUUIDCount);
			scriptAssetUUIDs.resize(componentUUIDCount);
			stream.ReadSpan<UUID>(scriptAssetUUIDs, componentUUIDCount);

			// Register user defined components.
			for (UUID componentUUID : scriptAssetUUIDs)
			{
				Handle<Script> componentScriptHandle = AssetManager::Instance->GetAsset<Script>(componentUUID);
				if (componentScriptHandle.IsValid())
				{
					Script* componentScript = ResourceManager::Instance->GetScript(componentScriptHandle);
					BuildEngine::Instance->RegisterComponent(componentScript->Name, m_Scene);
					HBL2_CORE_TRACE("Successfully resgistered user component: {0}", componentScript->Name);
				}
				else
				{
					HBL2_CORE_ERROR("Could not load component with UUID: {}", componentUUID);
				}
			}
		}

		// Deserialize user defined helper script UUIDs.
		{
			scriptAssetUUIDs.clear();
			uint32_t helperScriptUUIDCount = 0;
			stream.ReadRaw(helperScriptUUIDCount);
			scriptAssetUUIDs.resize(helperScriptUUIDCount);
			stream.ReadSpan<UUID>(scriptAssetUUIDs, helperScriptUUIDCount);

			// Register user defined helper scripts.
			for (UUID helperScriptUUID : scriptAssetUUIDs)
			{
				Handle<Script> helperScriptHandle = AssetManager::Instance->GetAsset<Script>(helperScriptUUID);

				if (!helperScriptHandle.IsValid())
				{
					HBL2_CORE_ERROR("Could not load helper script with UUID: {}", helperScriptUUID);
				}
			}
		}

		uint32_t entityCount;
		stream.ReadRaw(entityCount);

		for (uint32_t i = 0; i < entityCount; i++)
		{
			RuntimeEntitySerializer entitySerializer(m_Scene);
			entitySerializer.Deserialize(stream);
		}
		
		// TODO: handle prefabs?

		return false;
	}
}
