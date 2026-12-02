#pragma once

#include "EditorPanel.h"

#include "Asset/AssetManager.h"
#include "Utilities/MeshUtilities.h"
#include "Utilities/TextureUtilities.h"
#include "Utilities/SlangReflection.h"
#include "Utilities/Collections/StaticArray.h"

#include "Serialization/MeshSerializer.h"

namespace HBL2::Editor
{
	class PropertiesPanel final : public EditorPanel
	{
	public:
		PropertiesPanel(const std::string& name, EditorPanelSystem* owner);

		virtual void OnAttach() override;
		virtual void OnCreate() override;
		virtual void OnOpen() override;
		virtual void OnRender(float ts) override;
		virtual void OnClose() override;
		virtual void OnDestroy() override;

	private:
		void DrawShaderProperties(Asset* asset);
		void DrawMaterialProperties(Asset* asset);
		void DrawTextureProperties(Asset* asset);
		void DrawSceneProperties(Asset* asset);
		void DrawPrefabProperties(Asset* asset);
		void DrawSoundProperties(Asset* asset);
		void DrawMeshProperties(Asset* asset);
		void DrawScriptProperties(Asset* asset);

	private:
		Handle<Asset> m_PreviouslySelectedAsset;
		bool m_PinAsset = false;
		bool m_IsAssetDirty = false;

		bool m_UseDefaultSaveButton = true;

		// Texture asset resources.
		bool m_ReimportTexture = false;
		bool m_UpdateTexture = false;
		TextureSettings m_TextureSettings = {};
		bool m_TextureFlip = false;
		StaticArray<int, 4> m_CurrentCompressionFormatItem = { 0, 0, 0, 0 };

		// Scene asset resources.
		bool m_ReimportScene = false;
		SceneDescriptor m_SceneDescriptor = {};

		// Prefab asset resources.
		bool m_ReimportPrefab = false;
		PrefabDescriptor m_PrefabDescriptor = {};

		// Mesh asset resources.
		bool m_ReimportMesh = false;
		MeshSettings m_MeshSettings = {};

		JobContext m_MaterialShaderReflectionCtx;
		ShaderReflectionData m_ShaderReflectionData;
		StaticArray<std::vector<uint8_t>, 8> m_ShaderUniformBufferData = {};
		uint32_t m_ShaderUniformBufferSize = 0;
		StaticArray<uint32_t, 8> m_ShaderUniformTextureData = {};
		uint32_t m_ShaderUniformTextureSize = 0;
		JobContext m_MaterialShaderResourceCtx;
		JobContext m_MaterialTextureLoadingCtx;
		JobContext m_ShaderTextureLoadingCtx;
		UUID m_CurrentShaderUUID = 0;
		bool m_MaterialShaderChanged = false;
		bool m_MaterialShaderNeedsReimport = false;
		bool m_MaterialNeedsReimport = false;
		bool m_MaterialShaderReflectionStarted = false;
		bool m_MaterialBindGroupNeedsReimport = false;

		ResourceTask<Material> m_MaterialTask = {};
        bool m_MaterialTaskStarted = false;
        bool m_PreviousMaterialTaskStillRunning = false;
        JobContext m_MaterialTaskCtx = {};

        bool m_SelectedShaderChanged = false;
        bool m_ShaderNeedsReimport = false;
        bool m_ShaderBindGroupNeedsReimport = false;
        bool m_ShaderTaskStarted = false;
        bool m_PreviousShaderTaskStillRunning = false;
		ResourceTask<Shader> m_ShaderTask = {};
	};
}
