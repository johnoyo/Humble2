#include "PropertiesPanel.h"

#include "Script/BuildEngine.h"
#include "ImGui/ImGuiRenderer.h"
#include "Systems/EditorPanelSystem.h"
#include "Platform/PlatformManager.h"

#include "UI/UserInterfaceUtilities.h"
#include "Utilities/PrefabUtilities.h"
#include "Serialization/ShaderSerializer.h"
#include "Serialization/MaterialSerializer.h"

#include "Inspectors/LinkEditor.h"
#include "Inspectors/CameraEditor.h"
#include "Inspectors/AnimationCurveEditor.h"

#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>

namespace HBL2::Editor
{
	template<typename T>
	static void DrawComponent(const std::string& name, Scene* ctx, std::function<void(T&)> drawUI)
	{
		const ImGuiTreeNodeFlags treeNodeFlags = ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_Framed
											   | ImGuiTreeNodeFlags_FramePadding | ImGuiTreeNodeFlags_AllowOverlap;

		if (ctx->HasComponent<T>(HBL2::Component::EditorVisible::SelectedEntity))
		{
			ImVec2 contentRegionAvailable = ImGui::GetContentRegionAvail();

			ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2{ 4, 4 });
			float lineHeight = GImGui->Font->LegacySize + GImGui->Style.FramePadding.y * 2.0f;
			bool opened = ImGui::TreeNodeEx((void*)typeid(T).hash_code(), treeNodeFlags, name.c_str());
			ImGui::PopStyleVar();
			ImGui::SameLine(contentRegionAvailable.x - lineHeight * 0.5f);

			bool removeComponent = false;

			if (ImGui::Button("-", ImVec2{ lineHeight, lineHeight }))
			{
				removeComponent = true;
			}

			if (opened)
			{
				auto& component = ctx->GetComponent<T>(HBL2::Component::EditorVisible::SelectedEntity);

				drawUI(component);

				ImGui::TreePop();
			}

			ImGui::Separator();

			if (removeComponent)
			{
				ctx->RemoveComponent<T>(HBL2::Component::EditorVisible::SelectedEntity);
			}
		}
	}

	template<typename T>
	static void AddComponentButton(const std::string& name, Scene* ctx)
	{
		if (!ctx->HasComponent<T>(HBL2::Component::EditorVisible::SelectedEntity))
		{
			if (ImGui::MenuItem(name.c_str()))
			{
				ctx->AddComponent<T>(HBL2::Component::EditorVisible::SelectedEntity);
				ImGui::CloseCurrentPopup();
			}
		}
	}

	static void SerializeSceneAssetMetadataFile(Handle<Asset> handle, SceneDescriptor& desc)
	{
		if (!AssetManager::Instance->IsAssetValid(handle))
		{
			return;
		}

		Asset* asset = AssetManager::Instance->GetAssetMetadata(handle);
		const std::filesystem::path& filePath = HBL2::Project::GetAssetFileSystemPath(asset->FilePath).string() + ".hblscene";

		std::ofstream fout(filePath, std::ios_base::out);

		YAML::Emitter out;
		out << YAML::BeginMap;
		out << YAML::Key << "Scene" << YAML::Value;
		out << YAML::BeginMap;
		out << YAML::Key << "UUID" << YAML::Value << asset->UUID;
		out << YAML::Key << "MaxEntities" << YAML::Value << desc.maxEntities;
		out << YAML::Key << "MaxComponents" << YAML::Value << desc.maxComponents;
		out << YAML::Key << "MaxSystems" << YAML::Value << desc.maxSystems;
		out << YAML::Key << "MaxJobsPerSystem" << YAML::Value << desc.maxJobsPerSystem;
		out << YAML::Key << "MaxStructuralCommandsPerFramePerThread" << YAML::Value << desc.maxStructuralCommandsPerFramePerThread;
		out << YAML::Key << "UseStructuralCommandBuffer" << YAML::Value << desc.useStructuralCommandBuffer;
		out << YAML::EndMap;
		out << YAML::EndMap;
		fout << out.c_str();
		fout.close();
	}

	static SceneDescriptor DeserializeSceneAssetMetadataFile(Asset* asset)
	{
		if (asset == nullptr)
		{
			return {};
		}

		SceneDescriptor desc = {};

		const std::filesystem::path& filePath = HBL2::Project::GetAssetFileSystemPath(asset->FilePath).string() + ".hblscene";

		if (!std::filesystem::exists(filePath))
		{
			return desc;
		}

		std::ifstream stream(filePath);
		std::stringstream ss;
		ss << stream.rdbuf();

		YAML::Node data = YAML::Load(ss.str());
		if (!data["Scene"].IsDefined())
		{
			HBL2_CORE_TRACE("Scene meta data file not valid: {0}", ss.str());
			return {};
		}

		const auto& sceneProperties = data["Scene"];
		if (sceneProperties)
		{
			desc.maxEntities = sceneProperties["MaxEntities"].as<uint32_t>();
			desc.maxComponents = sceneProperties["MaxComponents"].as<uint32_t>();
			desc.maxSystems = sceneProperties["MaxSystems"].as<uint32_t>();
			desc.maxJobsPerSystem = sceneProperties["MaxJobsPerSystem"].as<uint32_t>();
			desc.maxStructuralCommandsPerFramePerThread = sceneProperties["MaxStructuralCommandsPerFramePerThread"].as<uint32_t>();
			desc.useStructuralCommandBuffer = sceneProperties["UseStructuralCommandBuffer"].as<bool>();
		}

		return desc;
	}

	static SceneDescriptor DeserializeSceneAssetMetadataFile(Handle<Asset> handle)
	{
		if (!AssetManager::Instance->IsAssetValid(handle))
		{
			return {};
		}

		Asset* asset = AssetManager::Instance->GetAssetMetadata(handle);

		return DeserializeSceneAssetMetadataFile(asset);
	}

	static bool GetVariantShaderConstantValueFromIndex(const ShaderDescriptor::RenderPipeline::PackedVariant& variant, uint32_t i)
	{
		if (i == 0) { return variant.shaderConstantBool0; }
		if (i == 1) { return variant.shaderConstantBool1; }
		if (i == 2) { return variant.shaderConstantBool2; }
		if (i == 3) { return variant.shaderConstantBool3; }
		if (i == 4) { return variant.shaderConstantBool4; }
		if (i == 5) { return variant.shaderConstantBool5; }
		if (i == 6) { return variant.shaderConstantBool6; }
		if (i == 7) { return variant.shaderConstantBool7; }
	}

	static void SyncVariantWithSpecializationConstant(uint32_t i, bool value, ShaderDescriptor::RenderPipeline::PackedVariant& variant)
	{
		if (i == 0) { variant.shaderConstantBool0 = (ShaderDescriptor::RenderPipeline::packed_size)value; return; }
		if (i == 1) { variant.shaderConstantBool1 = (ShaderDescriptor::RenderPipeline::packed_size)value; return; }
		if (i == 2) { variant.shaderConstantBool2 = (ShaderDescriptor::RenderPipeline::packed_size)value; return; }
		if (i == 3) { variant.shaderConstantBool3 = (ShaderDescriptor::RenderPipeline::packed_size)value; return; }
		if (i == 4) { variant.shaderConstantBool4 = (ShaderDescriptor::RenderPipeline::packed_size)value; return; }
		if (i == 5) { variant.shaderConstantBool5 = (ShaderDescriptor::RenderPipeline::packed_size)value; return; }
		if (i == 6) { variant.shaderConstantBool6 = (ShaderDescriptor::RenderPipeline::packed_size)value; return; }
		if (i == 7) { variant.shaderConstantBool7 = (ShaderDescriptor::RenderPipeline::packed_size)value; return; }
	}

	PropertiesPanel::PropertiesPanel(const std::string& name, EditorPanelSystem* owner)
	{
		m_Owner = owner;
		Name = name;
	}

	void PropertiesPanel::OnAttach()
	{
	}

	void PropertiesPanel::OnCreate()
	{
	}

	void PropertiesPanel::OnOpen()
	{
	}

	void PropertiesPanel::OnRender(float ts)
	{
		Scene* activeScene = m_Owner->m_ActiveScene;

		ImGui::Begin(Name.c_str(), &m_CloseState);

		const ImGuiTreeNodeFlags treeNodeFlags = ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_Framed
											   | ImGuiTreeNodeFlags_FramePadding | ImGuiTreeNodeFlags_AllowOverlap;

		if (HBL2::Component::EditorVisible::SelectedEntity != Entity::Null)
		{
			// Tag component.
			if (activeScene->HasComponent<HBL2::Component::Tag>(HBL2::Component::EditorVisible::SelectedEntity))
			{
				auto& tag = activeScene->GetComponent<HBL2::Component::Tag>(HBL2::Component::EditorVisible::SelectedEntity).Name;

				char buffer[256];
				std::memset(buffer, 0, sizeof(buffer));
				std::strcpy(buffer, tag.c_str());

				if (ImGui::InputText("Tag", buffer, sizeof(buffer)))
				{
					tag = std::string(buffer);
				}

				ImGui::Separator();
			}

			// Transform component.
			if (activeScene->HasComponent<HBL2::Component::Transform>(HBL2::Component::EditorVisible::SelectedEntity))
			{
				if (ImGui::TreeNodeEx((void*)typeid(HBL2::Component::Transform).hash_code(), treeNodeFlags, "Transform"))
				{
					auto& transform = activeScene->GetComponent<HBL2::Component::Transform>(HBL2::Component::EditorVisible::SelectedEntity);

					// m_Owner->DrawDefaultEditor<HBL2::Component::Transform>(transform);

					ImGui::DragFloat3("Translation", glm::value_ptr(transform.Translation), 0.25f);
					ImGui::DragFloat3("Rotation", glm::value_ptr(transform.Rotation), 0.25f);
					ImGui::DragFloat3("Scale", glm::value_ptr(transform.Scale), 0.25f);

					ImGui::TreePop();
				}

				ImGui::Separator();
			}

			DrawComponent<HBL2::Component::Link>("Link", activeScene, [this, activeScene](HBL2::Component::Link& link)
			{
				bool renderBaseEditor = true;

				if (m_Owner->HasCustomEditor<HBL2::Component::Link>())
				{
					renderBaseEditor = m_Owner->DrawCustomEditor<HBL2::Component::Link, LinkEditor>(link);
				}

				if (renderBaseEditor)
				{
					ImGui::InputScalar("Parent", ImGuiDataType_U32, &link.Parent);

					if (ImGui::BeginDragDropTarget())
					{
						if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("Entity_UUID"))
						{
							UUID parentEntityUUID = *((UUID*)payload->Data);
							UUID childEntityUUID = activeScene->GetComponent<HBL2::Component::ID>(HBL2::Component::EditorVisible::SelectedEntity).Identifier;
							if (childEntityUUID != parentEntityUUID)
							{
								link.Parent = parentEntityUUID;
							}
						}

						ImGui::EndDragDropTarget();
					}

					if (ImGui::BeginPopupContextItem())
					{
						if (ImGui::MenuItem("Unparent"))
						{
							link.Parent = 0;
						}

						ImGui::EndPopup();
					}
				}
			});

			DrawComponent<HBL2::Component::Camera>("Camera", activeScene, [this](HBL2::Component::Camera& camera)
			{
				bool renderBaseEditor = true;

				if (m_Owner->HasCustomEditor<HBL2::Component::Camera>())
				{
					renderBaseEditor = m_Owner->DrawCustomEditor<HBL2::Component::Camera, CameraEditor>(camera);
				}

				if (renderBaseEditor)
				{
					ImGui::Checkbox("Enabled", &camera.Enabled);
					ImGui::Checkbox("Primary", &camera.Primary);
					ImGui::SliderFloat("Near", &camera.Near, 0, 100);
					ImGui::SliderFloat("Far", &camera.Far, 100, 1500);
					ImGui::SliderFloat("FOV", &camera.Fov, 0, 120);
					ImGui::SliderFloat("Aspect Ratio", &camera.AspectRatio, 0, 3);
					ImGui::SliderFloat("Exposure", &camera.Exposure, 0, 50);
					ImGui::SliderFloat("Gamma", &camera.Gamma, 0, 4);
					ImGui::SliderFloat("Zoom Level", &camera.ZoomLevel, 0, 500);

					// Camera type.
					{
						const char* options[] = { "Perspective", "Orthographic" };
						int currentItem = (int)camera.Type;

						if (ImGui::Combo("Type", &currentItem, options, IM_ARRAYSIZE(options)))
						{
							camera.Type = (HBL2::Component::Camera::EType)currentItem;
						}
					}
				}
			});

			DrawComponent<HBL2::Component::Sprite>("Sprite", activeScene, [this](HBL2::Component::Sprite& sprite)
			{
				uint32_t materialHandle = sprite.Material.Get().Pack();

				ImGui::Checkbox("Enabled", &sprite.Enabled);

				ImGui::InputScalar("Material", ImGuiDataType_U32, (void*)(intptr_t*)&materialHandle);

				if (ImGui::BeginDragDropTarget())
				{
					if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("Content_Browser_Item_Material"))
					{
						uint32_t packedAssetHandle = *((uint32_t*)payload->Data);
						Handle<Asset> assetHandle = Handle<Asset>::UnPack(packedAssetHandle);

						sprite.Material = assetHandle;
						AssetManager::Instance->GetAsset<Material>(assetHandle);
					}

					ImGui::EndDragDropTarget();
				}
			});

			DrawComponent<HBL2::Component::StaticMesh>("StaticMesh", activeScene, [this](HBL2::Component::StaticMesh& mesh)
			{
				uint32_t meshHandle = mesh.Mesh.Get().Pack();
				uint32_t materialHandle = mesh.Material.Get().Pack();

				ImGui::Checkbox("Enabled", &mesh.Enabled);
				ImGui::InputScalar("Mesh", ImGuiDataType_U32, (void*)(intptr_t*)&meshHandle);

				if (ImGui::BeginDragDropTarget())
				{
					if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("Content_Browser_Item_Mesh"))
					{
						uint32_t packedAssetHandle = *((uint32_t*)payload->Data);
						Handle<Asset> assetHandle = Handle<Asset>::UnPack(packedAssetHandle);

						if (assetHandle.IsValid())
						{
							MeshSerializer serializer(assetHandle);
							serializer.SerializeWithDefaultMetadata();
						}

						mesh.Mesh = assetHandle;
						AssetManager::Instance->GetAsset<Mesh>(assetHandle);
					}

					ImGui::EndDragDropTarget();
				}

				ImGui::InputScalar("Material", ImGuiDataType_U32, (void*)(intptr_t*)&materialHandle);

				if (ImGui::BeginDragDropTarget())
				{
					if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("Content_Browser_Item_Material"))
					{
						uint32_t packedAssetHandle = *((uint32_t*)payload->Data);
						Handle<Asset> assetHandle = Handle<Asset>::UnPack(packedAssetHandle);

						mesh.Material = assetHandle;
						AssetManager::Instance->GetAsset<Material>(assetHandle);
					}

					ImGui::EndDragDropTarget();
				}
			});

			DrawComponent<HBL2::Component::SkinnedMesh>("SkinnedMesh", activeScene, [this](HBL2::Component::SkinnedMesh& mesh)
			{
				// ...
			});

			DrawComponent<HBL2::Component::SkinnedSubMesh>("SkinnedSubMesh", activeScene, [this](HBL2::Component::SkinnedSubMesh& mesh)
			{
				uint32_t meshHandle = mesh.Mesh.Get().Pack();
				uint32_t materialHandle = mesh.Material.Get().Pack();

				ImGui::Checkbox("Enabled", &mesh.Enabled);
				ImGui::InputScalar("Mesh", ImGuiDataType_U32, (void*)(intptr_t*)&meshHandle);

				if (ImGui::BeginDragDropTarget())
				{
					if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("Content_Browser_Item_Mesh"))
					{
						uint32_t packedAssetHandle = *((uint32_t*)payload->Data);
						Handle<Asset> assetHandle = Handle<Asset>::UnPack(packedAssetHandle);

						if (assetHandle.IsValid())
						{
							MeshSerializer serializer(assetHandle);
							serializer.SerializeWithDefaultMetadata();
						}

						mesh.Mesh = assetHandle;
						AssetManager::Instance->GetAsset<Mesh>(assetHandle);
					}

					ImGui::EndDragDropTarget();
				}

				ImGui::InputScalar("Material", ImGuiDataType_U32, (void*)(intptr_t*)&materialHandle);

				if (ImGui::BeginDragDropTarget())
				{
					if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("Content_Browser_Item_Material"))
					{
						uint32_t packedAssetHandle = *((uint32_t*)payload->Data);
						Handle<Asset> assetHandle = Handle<Asset>::UnPack(packedAssetHandle);

						mesh.Material = assetHandle;
						AssetManager::Instance->GetAsset<Material>(assetHandle);
					}

					ImGui::EndDragDropTarget();
				}
			});

			DrawComponent<HBL2::Component::Animation>("Animation", activeScene, [this](HBL2::Component::Animation& animation)
			{
				ImGui::Checkbox("Enabled", &animation.Enabled);
				ImGui::Checkbox("Enable Looping", &animation.EnableLooping);
				ImGui::SliderInt("DefaultClip", &animation.DefaultClip, 0, animation.ClipsCount - 1);
				ImGui::SliderInt("CurrentClip", &animation.CurrentClip, 0, animation.ClipsCount - 1);
				ImGui::DragFloat("Speed", &animation.Speed, 0.05f, 0.0f);
				ImGui::DragFloat("TransitionDuration", &animation.TransitionDuration, 0.05f, 0.0f);
			});

			DrawComponent<HBL2::Component::SkeletonPose>("SkeletonPose", activeScene, [this](HBL2::Component::SkeletonPose& skeletonPose)
			{
				// ...
			});

			DrawComponent<HBL2::Component::Light>("Light", activeScene, [this](HBL2::Component::Light& light)
			{
				ImGui::Checkbox("Enabled", &light.Enabled);

				// Light type.
				{
					const char* options[] = { "Directional", "Point", "Spot" };
					int currentItem = (int)light.Type;

					if (ImGui::Combo("Type", &currentItem, options, IM_ARRAYSIZE(options)))
					{
						light.Type = (HBL2::Component::Light::EType)currentItem;
					}
				}

				ImGui::Checkbox("CastsShadows", &light.CastsShadows);
				ImGui::SliderFloat("Intensity", &light.Intensity, 0, 30);

				ImGui::ColorEdit3("Color", glm::value_ptr(light.Color));

				ImGui::SliderFloat("ConstantBias", &light.ConstantBias, 0.0f, 2.5f, "%.3f");
				ImGui::SliderFloat("SlopeBias", &light.SlopeBias, 0.0f, 2.5f, "%.3f");
				ImGui::SliderFloat("NormalOffsetScale", &light.NormalOffsetScale, 0.0f, 0.5f, "%.3f");
				ImGui::SliderFloat("FieldOfView", &light.FieldOfView, 0.0f, 170.0f);

				if (light.Type == HBL2::Component::Light::EType::Spot)
				{
					ImGui::SliderFloat("Distance", &light.Distance, 0, 150);
					ImGui::SliderFloat("InnerCutOff", &light.InnerCutOff, 0, 50);
					ImGui::SliderFloat("OuterCutOff", &light.OuterCutOff, 0, 50);
				}
				else if (light.Type == HBL2::Component::Light::EType::Point)
				{
					ImGui::SliderFloat("Distance", &light.Distance, 0, 150);
				}
				else if (light.Type == HBL2::Component::Light::EType::Directional)
				{
					ImGui::Checkbox("FollowMainCamera", &light.FollowMainCamera);
				}
			});

			DrawComponent<HBL2::Component::SkyLight>("SkyLight", activeScene, [this](HBL2::Component::SkyLight& skyLight)
			{
				ImGui::Checkbox("Enabled", &skyLight.Enabled);

				uint32_t textureHandle = skyLight.EquirectangularMap.Get().Pack();

				ImGui::InputScalar("Equirectangular Map", ImGuiDataType_U32, (void*)(intptr_t*)&textureHandle);

				if (ImGui::BeginDragDropTarget())
				{
					if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("Content_Browser_Item_Texture"))
					{
						uint32_t packedAssetHandle = *((uint32_t*)payload->Data);
						Handle<Asset> assetHandle = Handle<Asset>::UnPack(packedAssetHandle);

						if (assetHandle.IsValid())
						{
							Asset* textureAsset = AssetManager::Instance->GetAssetMetadata(assetHandle);

							if (!std::filesystem::exists(HBL2::Project::GetAssetFileSystemPath(textureAsset->FilePath).string() + ".hbltexture"))
							{
								TextureUtilities::Get().CreateAssetMetadataFile(assetHandle);
							}
						}

						skyLight.EquirectangularMap = assetHandle;
						AssetManager::Instance->GetAsset<Texture>(assetHandle);
					}

					ImGui::EndDragDropTarget();
				}

				if (ImGui::Button("Update"))
				{
					skyLight.Converted = false;
				}
			});

			DrawComponent<HBL2::Component::AudioSource>("AudioSource", activeScene, [this](HBL2::Component::AudioSource& audioSource)
			{
				uint32_t soundHandle = audioSource.Sound.Pack();

				ImGui::InputScalar("Sound", ImGuiDataType_U32, (void*)(intptr_t*)&soundHandle);

				if (ImGui::BeginDragDropTarget())
				{
					if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("Content_Browser_Item_Sound"))
					{
						uint32_t packedAssetHandle = *((uint32_t*)payload->Data);
						Handle<Asset> assetHandle = Handle<Asset>::UnPack(packedAssetHandle);

						if (assetHandle.IsValid())
						{
							Asset* soundAsset = AssetManager::Instance->GetAssetMetadata(assetHandle);

							if (!std::filesystem::exists(HBL2::Project::GetAssetFileSystemPath(soundAsset->FilePath).string() + ".hblsound"))
							{
								std::ofstream fout(HBL2::Project::GetAssetFileSystemPath(soundAsset->FilePath).string() + ".hblsound", std::ios_base::out);

								YAML::Emitter out;
								out << YAML::BeginMap;
								out << YAML::Key << "Sound" << YAML::Value;
								out << YAML::BeginMap;
								out << YAML::Key << "UUID" << YAML::Value << soundAsset->UUID;
								out << YAML::EndMap;
								out << YAML::EndMap;
								fout << out.c_str();
								fout.close();
							}
						}

						audioSource.Sound = AssetManager::Instance->GetAsset<Sound>(assetHandle);
					}

					ImGui::EndDragDropTarget();
				}

				ImGui::DragFloat("Volume", &audioSource.Volume, 0.05f, 0.f, 1.f);
				ImGui::DragFloat("Pitch", &audioSource.Pitch, 0.1f, 0.5f, 2.f);

				// PlaybackState.
				{
					const char* options[] = { "Stopped", "Playing", "Paused" };
					int currentItem = (uint8_t)audioSource.State;

					if (ImGui::Combo("Type", &currentItem, options, IM_ARRAYSIZE(options)))
					{
						audioSource.State = (HBL2::Component::AudioSource::PlaybackState)currentItem;
					}
				}

				static bool loop = false;
				ImGui::Checkbox("Loop", &loop);

				if (loop)
				{
					audioSource.Flags |= HBL2::Component::AudioSource::AudioFlags::Looping;
				}
				else
				{
					audioSource.Flags &= ~HBL2::Component::AudioSource::AudioFlags::Looping;
				}

				static bool spatialised = false;
				ImGui::Checkbox("Spatialised", &spatialised);

				if (spatialised)
				{
					audioSource.Flags |= HBL2::Component::AudioSource::AudioFlags::Spatialised;
				}
				else
				{
					audioSource.Flags &= ~HBL2::Component::AudioSource::AudioFlags::Spatialised;
				}

				if (!loop && !spatialised)
				{
					audioSource.Flags = 0;
				}
			});

			DrawComponent<HBL2::Component::AudioListener>("AudioListener", activeScene, [this](HBL2::Component::AudioListener& audioListener)
			{
				ImGui::Checkbox("Enabled", &audioListener.Enabled);
			});

			DrawComponent<HBL2::Component::Rigidbody2D>("Rigidbody2D", activeScene, [this](HBL2::Component::Rigidbody2D& rb2d)
			{
				ImGui::Checkbox("Enabled", &rb2d.Enabled);

				// Rigidbody type.
				{
					const char* options[] = { "Static", "Kinematic", "Dynamic" };
					int currentItem = (int)rb2d.Type;

					if (ImGui::Combo("Type", &currentItem, options, IM_ARRAYSIZE(options)))
					{
						rb2d.Type = (Physics::BodyType)currentItem;
					}
				}

				ImGui::Checkbox("FixedRotation", &rb2d.FixedRotation);
			});

			DrawComponent<HBL2::Component::BoxCollider2D>("BoxCollider2D", activeScene, [this](HBL2::Component::BoxCollider2D& bc2d)
			{
				ImGui::Checkbox("Enabled", &bc2d.Enabled);
				ImGui::Checkbox("Trigger", &bc2d.Trigger);
				ImGui::SliderFloat("Density", &bc2d.Density, 0.0f, 10.0f);
				ImGui::SliderFloat("Friction", &bc2d.Friction, 0.0f, 1.0f);
				ImGui::SliderFloat("Restitution", &bc2d.Restitution, 0.0f, 1.0f);

				if (ImGui::DragFloat2("Size", glm::value_ptr(bc2d.Size)))
				{
					bc2d.Dirty = true;
				}

				if (ImGui::DragFloat2("Offset", glm::value_ptr(bc2d.Offset)))
				{
					bc2d.Dirty = true;
				}
			});

			DrawComponent<HBL2::Component::Rigidbody>("Rigidbody", activeScene, [this](HBL2::Component::Rigidbody& rb)
			{
				ImGui::Checkbox("Enabled", &rb.Enabled);

				ImGui::SliderFloat("Friction", &rb.Friction, 0.0f, 1.0f);
				ImGui::SliderFloat("GravityFactor", &rb.GravityFactor, 0.0f, 3.0f);

				if (ImGui::Checkbox("Trigger", &rb.Trigger))
				{
					rb.Dirty = true;
				}

				// Rigidbody type.
				{
					const char* options[] = { "Static", "Kinematic", "Dynamic" };
					int currentItem = (int)rb.Type;

					if (ImGui::Combo("Type", &currentItem, options, IM_ARRAYSIZE(options)))
					{
						rb.Type = (Physics::BodyType)currentItem;
					}
				}

				// Rigidbody type.
				{
					const char* options[] = { "Discrete", "Continuos" };
					int currentItem = (int)rb.MotionQuality;

					if (ImGui::Combo("MotionQuality", &currentItem, options, IM_ARRAYSIZE(options)))
					{
						rb.MotionQuality = (HBL2::Component::Rigidbody::EMotionQuality)currentItem;
					}
				}
			});

			DrawComponent<HBL2::Component::BoxCollider>("BoxCollider", activeScene, [this](HBL2::Component::BoxCollider& bc)
			{
				ImGui::Checkbox("Enabled", &bc.Enabled);
				ImGui::DragFloat3("Size", glm::value_ptr(bc.Size));
			});

			DrawComponent<HBL2::Component::SphereCollider>("SphereCollider", activeScene, [this](HBL2::Component::SphereCollider& sc)
			{
				ImGui::Checkbox("Enabled", &sc.Enabled);
				ImGui::DragFloat("Radius", &sc.Radius);
			});

			DrawComponent<HBL2::Component::CapsuleCollider>("CapsuleCollider", activeScene, [this](HBL2::Component::CapsuleCollider& cc)
			{
				ImGui::Checkbox("Enabled", &cc.Enabled);
				ImGui::DragFloat("Height", &cc.Height);
				ImGui::DragFloat("Radius", &cc.Radius);
			});

			DrawComponent<HBL2::Component::TerrainCollider>("TerrainCollider", activeScene, [this](HBL2::Component::TerrainCollider& tc)
			{
				ImGui::Checkbox("Enabled", &tc.Enabled);
				ImGui::DragInt2("ViewedCoord", glm::value_ptr(tc.ViewedCoord));
			});

			DrawComponent<HBL2::Component::Terrain>("Terrain", activeScene, [this](HBL2::Component::Terrain& t)
			{
				// Normalisation mode.
				{
					const char* options[] = { "Fixed", "Infinite" };
					int currentItem = (int)t.NormaliseMode;

					if (ImGui::Combo("Type", &currentItem, options, IM_ARRAYSIZE(options)))
					{
						t.NormaliseMode = (HBL2::Component::Terrain::ENormaliseMode)currentItem;
					}
				}

				if (t.NormaliseMode == HBL2::Component::Terrain::ENormaliseMode::LOCAL)
				{
					uint32_t textureHandle = t.HeightMap.Get().Pack();

					ImGui::InputScalar("Height Map", ImGuiDataType_U32, (void*)(intptr_t*)&textureHandle);

					if (ImGui::BeginDragDropTarget())
					{
						if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("Content_Browser_Item_Texture"))
						{
							uint32_t packedAssetHandle = *((uint32_t*)payload->Data);
							Handle<Asset> assetHandle = Handle<Asset>::UnPack(packedAssetHandle);

							if (assetHandle.IsValid())
							{
								Asset* textureAsset = AssetManager::Instance->GetAssetMetadata(assetHandle);

								if (!std::filesystem::exists(HBL2::Project::GetAssetFileSystemPath(textureAsset->FilePath).string() + ".hbltexture"))
								{
									TextureUtilities::Get().CreateAssetMetadataFile(assetHandle);
								}
							}

							t.HeightMap = assetHandle;
						}

						ImGui::EndDragDropTarget();
					}

					static int gridSize = 3;

					if (ImGui::SliderInt("Grid Size", &gridSize, 1, 7))
					{
						if (gridSize % 2 == 0)
						{
							gridSize++;
						}

						t.NumberOfChunks = gridSize * gridSize;
					}

					ImGui::Checkbox("Use Falloff Map", &t.UseFalloffMap);
				}

				ImGui::DragInt("Seed", (int*)&t.Seed);
				ImGui::DragFloat("HeightMultiplier", &t.HeightMultiplier);
				ImGui::DragFloat("Scale", &t.Scale);
				ImGui::DragFloat("NoiseScale", &t.NoiseScale);
				ImGui::DragFloat2("Offset", glm::value_ptr(t.Offset));

				uint32_t materialHandle = t.Material.Get().Pack();

				ImGui::InputScalar("Material", ImGuiDataType_U32, (void*)(intptr_t*)&materialHandle);

				if (ImGui::BeginDragDropTarget())
				{
					if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("Content_Browser_Item_Material"))
					{
						uint32_t packedAssetHandle = *((uint32_t*)payload->Data);
						Handle<Asset> assetHandle = Handle<Asset>::UnPack(packedAssetHandle);

						t.Material = assetHandle;
						AssetManager::Instance->GetAsset<Material>(assetHandle);
					}

					ImGui::EndDragDropTarget();
				}

				ImGui::Checkbox("AddColliders", &t.AddColliders);

				{
					bool changed = false;

					if (ImGui::CollapsingHeader("Terrain LOD"))
					{
						ImGui::TextUnformatted("Detail Levels");
						ImGui::Separator();

						// Keep at least one LOD level.
						for (size_t i = 0; i < t.DetailLevels.size(); ++i)
						{
							ImGui::PushID((int)i);

							auto& level = t.DetailLevels[i];

							ImGui::BeginGroup();
							ImGui::Text("LOD %zu", i);

							changed |= ImGui::SliderInt("Mesh LOD", &level.Lod, 0, 5);
							changed |= ImGui::DragFloat("Visible Distance", &level.VisibleDstThreshold, 1.0f, 0.0f, 100000.0f, "%.1f");

							// Remove button for all but the last remaining item.
							if (t.DetailLevels.size() > 1)
							{
								if (ImGui::Button("Remove"))
								{
									t.DetailLevels.erase(t.DetailLevels.begin() + (ptrdiff_t)i);
									changed = true;
									ImGui::EndGroup();
									ImGui::PopID();
									break;
								}
							}

							ImGui::EndGroup();
							ImGui::Separator();
							ImGui::PopID();
						}

						if (t.DetailLevels.size() < 6)
						{
							if (ImGui::Button("Add Detail Level"))
							{
								int32_t nextLod = 0;
								float nextDistance = 200.0f;

								if (!t.DetailLevels.empty())
								{
									nextLod = std::min(t.DetailLevels.back().Lod + 1, 5);
									nextDistance = t.DetailLevels.back().VisibleDstThreshold + 200.0f;
								}

								t.DetailLevels.push_back({
									.Lod = nextLod,
									.VisibleDstThreshold = nextDistance,
								});

								changed = true;
							}
						}

						ImGui::SameLine();
						if (ImGui::Button("Reset Defaults"))
						{
							t.DetailLevels.clear();
							t.DetailLevels.push_back({ .Lod = 0, .VisibleDstThreshold = 200.0f });
							t.DetailLevels.push_back({ .Lod = 2, .VisibleDstThreshold = 400.0f });
							t.DetailLevels.push_back({ .Lod = 5, .VisibleDstThreshold = 600.0f });
							changed = true;
						}

						// Sort by distance.
						if (changed)
						{
							std::sort(t.DetailLevels.begin(), t.DetailLevels.end(), [](const auto& a, const auto& b)
							{
								return a.VisibleDstThreshold < b.VisibleDstThreshold;
							});

							// Clamp LODs and enforce non-decreasing distances.
							for (uint32_t i = 0; i < t.DetailLevels.size(); ++i)
							{
								t.DetailLevels[i].Lod = std::max(0, t.DetailLevels[i].Lod);

								if (i > 0)
								{
									t.DetailLevels[i].VisibleDstThreshold = std::max(t.DetailLevels[i].VisibleDstThreshold, t.DetailLevels[i - 1].VisibleDstThreshold);
								}
							}

							t.MaxViewDst = t.DetailLevels.back().VisibleDstThreshold;
							t.ChunksVisibleInViewDst = std::max(1, (int32_t)(t.MaxViewDst / t.ChunkSize));
						}

						ImGui::Spacing();
						ImGui::Text("Max View Distance: %.1f", t.MaxViewDst);
						ImGui::Text("Chunks Visible In View Distance: %d", t.ChunksVisibleInViewDst);
					}
				}

				if (ImGui::Button("Regenerate"))
				{
					t.Regenerate = true;
				}
			});

			DrawComponent<HBL2::Component::TerrainChunk>("TerrainChunk", activeScene, [this](HBL2::Component::TerrainChunk& tc)
			{
				ImGui::Checkbox("Visible", &tc.Visible);
				ImGui::DragInt("LevelOfDetail", (int*)&tc.LevelOfDetail);
			});

			DrawComponent<HBL2::Component::AnimationCurve>("AnimationCurve", activeScene, [this](HBL2::Component::AnimationCurve& curve)
			{
				if (m_Owner->HasCustomEditor<HBL2::Component::AnimationCurve>())
				{
					m_Owner->DrawCustomEditor<HBL2::Component::AnimationCurve, AnimationCurveEditor>(curve);
				}
			});

			DrawComponent<HBL2::Component::PrefabInstance>("PrefabInstance", activeScene, [this](HBL2::Component::PrefabInstance& pi)
			{
				ImGui::Checkbox("Override From Source", &pi.Override);
			});

			// Iterate over all registered meta types.
			Reflect::ForEachRegisteredType([&](const Reflect::TypeEntry& entry)
			{
				if (entry.hasInRegistry(&activeScene->GetRegistry(), HBL2::Component::EditorVisible::SelectedEntity))
				{
					std::string componentName = BuildEngine::Instance->CleanComponentNameO3(std::string(entry.typeName));
					ImVec2 contentRegionAvailable = ImGui::GetContentRegionAvail();

					ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2{ 4, 4 });
					float lineHeight = GImGui->Font->LegacySize + GImGui->Style.FramePadding.y * 2.0f;
					bool opened = ImGui::TreeNodeEx((void*)entry.typeId, treeNodeFlags, componentName.c_str());
					ImGui::PopStyleVar();
					ImGui::SameLine(contentRegionAvailable.x - lineHeight * 0.5f);

					bool removeComponent = false;

					if (ImGui::Button("-", ImVec2{ lineHeight, lineHeight }))
					{
						removeComponent = true;
					}

					if (opened)
					{
						Reflect::Any componentMeta = entry.getFromRegistry(&activeScene->GetRegistry(), HBL2::Component::EditorVisible::SelectedEntity);
						HBL2::EditorUtilities::Get().DrawDefaultEditor(componentMeta);

						ImGui::TreePop();
					}

					ImGui::Separator();

					if (removeComponent)
					{
						entry.removeFromRegistry(&activeScene->GetRegistry(), HBL2::Component::EditorVisible::SelectedEntity);
					}
				}
			});

			// Add component button.
			if (ImGui::Button("Add Component"))
			{
				ImGui::OpenPopup("AddComponent");
			}

			if (ImGui::BeginPopup("AddComponent"))
			{
				AddComponentButton<HBL2::Component::Sprite>("Sprite", activeScene);
				AddComponentButton<HBL2::Component::StaticMesh>("StaticMesh", activeScene);
				AddComponentButton<HBL2::Component::SkinnedSubMesh>("SkinnedSubMesh", activeScene);
				AddComponentButton<HBL2::Component::Animation>("Animation", activeScene);
				AddComponentButton<HBL2::Component::Camera>("Camera", activeScene);
				AddComponentButton<HBL2::Component::Link>("Link", activeScene);
				AddComponentButton<HBL2::Component::Light>("Light", activeScene);
				AddComponentButton<HBL2::Component::SkyLight>("SkyLight", activeScene);
				AddComponentButton<HBL2::Component::AudioSource>("AudioSource", activeScene);
				AddComponentButton<HBL2::Component::Rigidbody2D>("Rigidbody2D", activeScene);
				AddComponentButton<HBL2::Component::BoxCollider2D>("BoxCollider2D", activeScene);
				AddComponentButton<HBL2::Component::Rigidbody>("Rigidbody", activeScene);
				AddComponentButton<HBL2::Component::BoxCollider>("BoxCollider", activeScene);
				AddComponentButton<HBL2::Component::SphereCollider>("SphereCollider", activeScene);
				AddComponentButton<HBL2::Component::CapsuleCollider>("CapsuleCollider", activeScene);
				AddComponentButton<HBL2::Component::Terrain>("Terrain", activeScene);
				AddComponentButton<HBL2::Component::AnimationCurve>("AnimationCurve", activeScene);

				// Iterate over all registered meta types.
				Reflect::ForEachRegisteredType([&](const Reflect::TypeEntry& entry)
				{
					if (!entry.hasInRegistry(&activeScene->GetRegistry(), HBL2::Component::EditorVisible::SelectedEntity))
					{
						std::string componentName = BuildEngine::Instance->CleanComponentNameO3(std::string(entry.typeName));
						if (ImGui::MenuItem(componentName.c_str()))
						{
							entry.addToRegistry(&activeScene->GetRegistry(), HBL2::Component::EditorVisible::SelectedEntity);
							ImGui::CloseCurrentPopup();
						}
					}
				});

				ImGui::EndPopup();
			}
		}
		else
		{
			if (m_Owner->m_SelectedAsset.IsValid())
			{
				auto* editorAssetManager = (EditorAssetManager*)AssetManager::Instance;
				Asset* asset = AssetManager::Instance->GetAssetMetadata(m_Owner->m_SelectedAsset.Get());

				// If selected asset changed reset dirty flag.
				if (m_Owner->m_SelectedAsset.Get() != m_PreviouslySelectedAsset)
				{
					m_IsAssetDirty = false;
				}

				m_UseDefaultSaveButton = true;

				if (asset == nullptr)
				{
					m_Owner->m_SelectedAsset.Release();
					return;
				}

				ImGui::Text(std::format("Asset: {}", asset->DebugName).c_str());
				ImGui::Text(std::format("Asset UUID: {}", asset->UUID).c_str());

				ImGui::NewLine();

				m_PinAsset = asset->Pinned;
				if (ImGui::Checkbox("Pinned", &m_PinAsset))
				{
					if (m_PinAsset)
					{
						AssetManager::Instance->PinAsset(m_Owner->m_SelectedAsset.Get());
					}
					else
					{
						AssetManager::Instance->UnpinAsset(m_Owner->m_SelectedAsset.Get());
					}

					m_IsAssetDirty = true;
				}

				ImGui::NewLine();

				switch (asset->Type)
				{
				case AssetType::Texture:
				{
					DrawTextureProperties(asset);
					break;
				}
				case AssetType::Shader:
				{
					DrawShaderProperties(asset);
					break;
				}
				case AssetType::Material:
				{
					DrawMaterialProperties(asset);
					break;
				}
				case AssetType::Mesh:
				{
					DrawMeshProperties(asset);
					break;
				}
				case AssetType::Sound:
				{
					DrawSoundProperties(asset);
					break;
				}
				case AssetType::Scene:
				{
					DrawSceneProperties(asset);
					break;
				}
				case AssetType::Prefab:
				{
					DrawPrefabProperties(asset);
					break;
				}
				case AssetType::Script:
				{
					DrawScriptProperties(asset);
					break;
				}
				default:
					break;
				}

				ImGui::NewLine();

				if (m_UseDefaultSaveButton)
				{
					if (ImGui::Button("Save"))
					{
						editorAssetManager->SaveAsset(m_Owner->m_SelectedAsset.Get());
					}
				}

				m_PreviouslySelectedAsset = m_Owner->m_SelectedAsset.Get();
			}
		}

		ImGui::End();
	}

	void PropertiesPanel::OnClose()
	{
	}

	void PropertiesPanel::OnDestroy()
	{
	}

	void PropertiesPanel::DrawShaderProperties(Asset* asset)
	{
		auto* editorAssetManager = (EditorAssetManager*)AssetManager::Instance;

		if (m_Owner->m_SelectedAsset.Get() != m_PreviouslySelectedAsset)
		{
            m_SelectedShaderChanged = true;
            m_ShaderNeedsReimport = false;
            m_ShaderBindGroupNeedsReimport = false;
            
            // If we changed selected shader but the previous one is still loading wait until is finished.
            if (m_ShaderTaskStarted && !m_ShaderTask.Finished())
            {
                ImGui::PushStyleColor(ImGuiCol_Text, { 1.0f, 1.0f, 0.0f, 1.0f });
                ImGui::Text("Loading shader asset...");
                ImGui::PopStyleColor();

                m_PreviousShaderTaskStillRunning = true;

                return;
            }
            else
            {
                m_PreviousShaderTaskStillRunning = false;
                m_ShaderTaskStarted = false;
                m_ShaderTask.ResourceHandle = {};
            }
		}
        
        if (m_PreviousShaderTaskStillRunning)
        {
            if (m_ShaderTaskStarted && !m_ShaderTask.Finished())
            {
                ImGui::PushStyleColor(ImGuiCol_Text, { 1.0f, 1.0f, 0.0f, 1.0f });
                ImGui::Text("Loading shader asset...");
                ImGui::PopStyleColor();

                return;
            }

            m_PreviousShaderTaskStillRunning = false;
            m_ShaderTaskStarted = false;
            m_ShaderTask.ResourceHandle = {};
        }

        if (!m_ShaderTask.ResourceHandle.IsValid() && !m_ShaderTaskStarted)
        {
            AssetManager::Instance->GetAssetAsync<Shader>(m_Owner->m_SelectedAsset.Get(), &m_ShaderTask);
            m_ShaderTaskStarted = true;
		}

        // Prevent continuation of the logic until the shader task has finished.
		if (!m_ShaderTask.Finished())
		{
			ImGui::PushStyleColor(ImGuiCol_Text, { 1.0f, 1.0f, 0.0f, 1.0f });
			ImGui::Text("Loading shader asset...");
			ImGui::PopStyleColor();
			return;
		}

		if (!m_ShaderTask.ResourceHandle.IsValid())
		{
			HBL2_CORE_ERROR("Failed to load shader asset!");
			ImGui::PushStyleColor(ImGuiCol_Text, { 1.0f, 0.0f, 0.0f, 1.0f });
			ImGui::Text("Failed to load shader asset!");
			ImGui::PopStyleColor();
			return;
		}

		Handle<Shader> handle = m_ShaderTask.ResourceHandle;

		if (m_SelectedShaderChanged)
		{
			HBL2_CORE_ERROR("Shader reimport");

            m_SelectedShaderChanged = false;
			m_ShaderNeedsReimport = true;

			m_ShaderReflectionData.Clear();

			JobSystem::Get().Execute(m_MaterialShaderReflectionCtx, [this, asset]()
            {
                Asset* shaderAsset = AssetManager::Instance->GetAssetMetadata(m_Owner->m_SelectedAsset.Get());

                const auto& shaderFileSystemPath = Project::GetAssetFileSystemPath(shaderAsset->FilePath);
                const std::filesystem::path& shaderPath = std::filesystem::exists(shaderFileSystemPath) ? shaderFileSystemPath : shaderAsset->FilePath;

                // TODO: When user defined compute shaders are a thing, update this so that it passes 'false' for them.
                ShaderUtilities::Get().Reflect(shaderPath.string(), &m_ShaderReflectionData, true);

                // Clear uniform buffer data.
                for (auto& data : m_ShaderUniformBufferData)
                {
                    data.clear();
                }
                std::memset(m_ShaderUniformTextureData.data(), 0, sizeof(uint32_t) * m_ShaderUniformTextureData.size());

                // Open shader metadata file.
                std::ifstream stream(shaderPath.string() + ".hblshader");

                if (!stream.is_open())
                {
                    HBL2_CORE_ERROR("Shader metadata file not found: {0}", shaderPath);
                }
                else
                {
                    std::stringstream ss;
                    ss << stream.rdbuf();

                    YAML::Node data = YAML::Load(ss.str());
                    if (!data["Shader"].IsDefined())
                    {
                        HBL2_CORE_TRACE("Shader not found: {0}", ss.str());
                        stream.close();
                    }
                    else
                    {
                        auto shaderProperties = data["Shader"];
                        if (shaderProperties && shaderProperties["BindGroup"].IsDefined())
                        {
                            // Retrieve new uniform buffer data.
                            for (const auto& descriptorSet : m_ShaderReflectionData.descriptorSets)
                            {
                                if (descriptorSet.set != 1)
                                {
                                    continue;
                                }

                                m_ShaderUniformBufferSize = 0;
                                m_ShaderUniformTextureSize = 0;

                                for (const auto& b : descriptorSet.bindings)
                                {
                                    if (b.type == ShaderResourceType::UniformBuffer || b.type == ShaderResourceType::UniformBufferDynamicOffset)
                                    {
                                        auto& uniformBufferBytes = m_ShaderUniformBufferData[m_ShaderUniformBufferSize++];
                                        uniformBufferBytes.clear();
                                        uniformBufferBytes.resize(b.size);

                                        const auto& bufferProp = shaderProperties["BindGroup"][b.name];

                                        if (bufferProp.IsDefined())
                                        {
                                            for (const auto& m : b.members)
                                            {
                                                const auto& memberProp = bufferProp[m.name];

                                                if (!memberProp.IsDefined())
                                                {
                                                    continue;
                                                }

                                                uint8_t* memberPtr = uniformBufferBytes.data() + m.offset;

                                                switch (m.typeInfo.base)
                                                {
                                                case MemberBaseType::Float:
                                                {
                                                    if (m.typeInfo.isArray)
                                                    {
                                                        const uint32_t stride = m.typeInfo.arrayCount > 0 ? m.size / m.typeInfo.arrayCount : 0;

                                                        for (uint32_t i = 0; i < m.typeInfo.arrayCount; ++i)
                                                        {
                                                            if (!memberProp[i].IsDefined())
                                                            {
                                                                continue;
                                                            }

                                                            float* f = reinterpret_cast<float*>(memberPtr + i * stride);

                                                            if (m.typeInfo.cols == 1)
                                                            {
                                                                *f = memberProp[i].as<float>();
                                                            }
                                                            else if (m.typeInfo.cols == 2)
                                                            {
                                                                const glm::vec2& vec2 = memberProp[i].as<glm::vec2>();

                                                                f[0] = vec2.x;
                                                                f[1] = vec2.y;
                                                            }
                                                            else if (m.typeInfo.cols == 3)
                                                            {
                                                                const glm::vec3& vec3 = memberProp[i].as<glm::vec3>();

                                                                f[0] = vec3.x;
                                                                f[1] = vec3.y;
                                                                f[2] = vec3.z;
                                                            }
                                                            else if (m.typeInfo.cols == 4)
                                                            {
                                                                const glm::vec4& vec4 = memberProp[i].as<glm::vec4>();

                                                                f[0] = vec4.x;
                                                                f[1] = vec4.y;
                                                                f[2] = vec4.z;
                                                                f[3] = vec4.w;
                                                            }
                                                        }
                                                    }
                                                    else
                                                    {
                                                        float* f = reinterpret_cast<float*>(memberPtr);

                                                        if (m.typeInfo.cols == 1)
                                                        {
                                                            *f = memberProp.as<float>();
                                                        }
                                                        else if (m.typeInfo.cols == 2)
                                                        {
                                                            const glm::vec2& vec2 = memberProp.as<glm::vec2>();

                                                            f[0] = vec2.x;
                                                            f[1] = vec2.y;
                                                        }
                                                        else if (m.typeInfo.cols == 3)
                                                        {
                                                            const glm::vec3& vec3 = memberProp.as<glm::vec3>();

                                                            f[0] = vec3.x;
                                                            f[1] = vec3.y;
                                                            f[2] = vec3.z;
                                                        }
                                                        else if (m.typeInfo.cols == 4)
                                                        {
                                                            const glm::vec4& vec4 = memberProp.as<glm::vec4>();

                                                            f[0] = vec4.x;
                                                            f[1] = vec4.y;
                                                            f[2] = vec4.z;
                                                            f[3] = vec4.w;
                                                        }
                                                    }
                                                    break;
                                                }
                                                }
                                            }
                                        }
                                    }
                                    else if (b.type == ShaderResourceType::SampledTexture || b.type == ShaderResourceType::CombinedTextureSampler || b.type == ShaderResourceType::StorageTexture)
                                    {
                                        const auto& textureProp = shaderProperties["BindGroup"][b.name];

                                        if (textureProp.IsDefined())
                                        {
                                            UUID textureMapUUID = textureProp.as<UUID>();

                                            auto handle = AssetManager::Instance->GetAsset<Texture>(textureMapUUID);
                                            auto assetHandle = AssetManager::Instance->GetHandleFromUUID(textureMapUUID);

                                            m_ShaderUniformTextureData[m_ShaderUniformTextureSize++] = assetHandle.Pack();
                                        }
                                    }
                                }
                            }
                        }
                        else
                        {
                            HBL2_CORE_TRACE("Shader {0} has an ill-formed metadata file.", shaderPath);
                        }
                    }

                    stream.close();
                }
            });
		}

		if (!JobSystem::Get().Busy(m_MaterialShaderReflectionCtx))
		{
			for (const auto& descriptorSet : m_ShaderReflectionData.descriptorSets)
			{
				if (descriptorSet.set != 1)
				{
					continue;
				}

				m_ShaderUniformBufferSize = 0;
				m_ShaderUniformTextureSize = 0;

				for (const auto& b : descriptorSet.bindings)
				{
					if (b.type == ShaderResourceType::UniformBuffer || b.type == ShaderResourceType::UniformBufferDynamicOffset)
					{
						auto& uniformBufferBytes = m_ShaderUniformBufferData[m_ShaderUniformBufferSize];

						ImGui::Text(b.name.c_str());

						bool dirty = false;
						uint32_t memberIndex = 0;

						for (const auto& m : b.members)
						{
							uint8_t* memberPtr = uniformBufferBytes.data() + m.offset;
							static std::vector<uint32_t> enableColorEdit(b.members.size(), 0);

							switch (m.typeInfo.base)
							{
							case MemberBaseType::Float:
							{
								if (m.typeInfo.isArray)
								{
									const uint32_t stride = m.typeInfo.arrayCount > 0 ? m.size / m.typeInfo.arrayCount : 0;

									for (uint32_t i = 0; i < m.typeInfo.arrayCount; ++i)
									{
										float* f = reinterpret_cast<float*>(memberPtr + i * stride);
										const std::string label = m.name + "[" + std::to_string(i) + "]";

										if (m.typeInfo.cols == 1)
										{
											dirty |= ImGui::InputFloat(label.c_str(), f, 0.f, 0.f, "%.5f");
										}
										else if (m.typeInfo.cols == 2)
										{
											dirty |= ImGui::InputFloat2(label.c_str(), f, "%.5f");
										}
										else if (m.typeInfo.cols == 3)
										{
											if (enableColorEdit[memberIndex])
											{
												dirty |= ImGui::ColorEdit3(label.c_str(), f, ImGuiColorEditFlags_DefaultOptions_);
											}
											else
											{
												dirty |= ImGui::InputFloat3(label.c_str(), f, "%.5f");
											}
											ImGui::SameLine();
											ImGui::Checkbox(std::string("##" + label).c_str(), (bool*)&enableColorEdit[memberIndex]);
											if (ImGui::BeginItemTooltip())
											{
												ImGui::Text("Enable / Disable color edit mode");
												ImGui::EndTooltip();
											}
										}
										else if (m.typeInfo.cols == 4)
										{
											if (enableColorEdit[memberIndex])
											{
												dirty |= ImGui::ColorEdit4(label.c_str(), f, ImGuiColorEditFlags_DefaultOptions_);
											}
											else
											{
												dirty |= ImGui::InputFloat4(label.c_str(), f, "%.5f");
											}
											ImGui::SameLine();
											ImGui::Checkbox(std::string("##" + label).c_str(), (bool*)&enableColorEdit[memberIndex]);
											if (ImGui::BeginItemTooltip())
											{
												ImGui::Text("Enable / Disable color edit mode");
												ImGui::EndTooltip();
											}
										}
									}
								}
								else
								{
									float* f = reinterpret_cast<float*>(memberPtr);

									if (m.typeInfo.cols == 1)
									{
										dirty |= ImGui::InputFloat(m.name.c_str(), f, 0.f, 0.f, "%.5f");
									}
									else if (m.typeInfo.cols == 2)
									{
										dirty |= ImGui::InputFloat2(m.name.c_str(), f, "%.5f");
									}
									else if (m.typeInfo.cols == 3)
									{
										if (enableColorEdit[memberIndex])
										{
											dirty |= ImGui::ColorEdit3(m.name.c_str(), f, ImGuiColorEditFlags_DefaultOptions_);
										}
										else
										{
											dirty |= ImGui::InputFloat3(m.name.c_str(), f, "%.5f");
										}
										ImGui::SameLine();
										ImGui::Checkbox(std::string("##" + m.name).c_str(), (bool*)&enableColorEdit[memberIndex]);
										if (ImGui::BeginItemTooltip())
										{
											ImGui::Text("Enable / Disable color edit mode");
											ImGui::EndTooltip();
										}
									}
									else if (m.typeInfo.cols == 4)
									{
										if (enableColorEdit[memberIndex])
										{
											dirty |= ImGui::ColorEdit4(m.name.c_str(), f, ImGuiColorEditFlags_DefaultOptions_);
										}
										else
										{
											dirty |= ImGui::InputFloat4(m.name.c_str(), f, "%.5f");
										}
										ImGui::SameLine();
										ImGui::Checkbox(std::string("##" + m.name).c_str(), (bool*)&enableColorEdit[memberIndex]);
										if (ImGui::BeginItemTooltip())
										{
											ImGui::Text("Enable / Disable color edit mode");
											ImGui::EndTooltip();
										}
									}
								}
								break;
							}
							}

							memberIndex++;
						}

						if (dirty)
						{
							Handle<BindGroup> shaderBindGroup = ResourceManager::Instance->GetShaderGlobalBindGroup(handle);
							ResourceManager::Instance->SetBufferData(shaderBindGroup, m_ShaderUniformBufferSize, uniformBufferBytes.data());

							// Submit map to render thread, to avoid modifying the data while the render thread renders the previous frame.
							Renderer::Instance->Submit([index = m_ShaderUniformBufferSize, handle]()
							{
								Handle<BindGroup> shaderBindGroup = ResourceManager::Instance->GetShaderGlobalBindGroup(handle);
								ResourceManager::Instance->MapBufferData(shaderBindGroup, index);
							});

							m_ShaderNeedsReimport = true;
						}

						m_ShaderUniformBufferSize++;
					}
					else if (b.type == ShaderResourceType::SampledTexture || b.type == ShaderResourceType::CombinedTextureSampler || b.type == ShaderResourceType::StorageTexture)
					{
						auto& userMapHandlePacked = m_ShaderUniformTextureData[m_ShaderUniformTextureSize++];

						ImGui::InputScalar(b.name.c_str(), ImGuiDataType_U32, (void*)(intptr_t*)&userMapHandlePacked);

						Handle<Asset> userMapAssetHandle = Handle<Asset>::UnPack(userMapHandlePacked);

						if (!m_ShaderBindGroupNeedsReimport && !AssetManager::Instance->IsAssetLoaded(userMapAssetHandle))
						{
							AssetManager::Instance->GetAssetAsync<Texture>(userMapAssetHandle, &m_ShaderTextureLoadingCtx);
						}

						if (ImGui::BeginDragDropTarget())
						{
							if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("Content_Browser_Item_Texture"))
							{
								userMapHandlePacked = *((uint32_t*)payload->Data);
								userMapAssetHandle = Handle<Asset>::UnPack(userMapHandlePacked);

								if (userMapAssetHandle.IsValid())
								{
									TextureUtilities::Get().CreateAssetMetadataFile(userMapAssetHandle);
								}

								AssetManager::Instance->GetAssetAsync<Texture>(userMapAssetHandle, &m_ShaderTextureLoadingCtx);

								m_ShaderBindGroupNeedsReimport = true;
							}

							ImGui::EndDragDropTarget();
						}
					}
				}
			}

			if (!JobSystem::Get().Busy(m_ShaderTextureLoadingCtx))
			{
				if (m_ShaderNeedsReimport || m_ShaderBindGroupNeedsReimport)
				{
					ShaderSerializer serializer(m_Owner->m_SelectedAsset.Get());

					serializer.SerializeBindGroupResources({
						.ReflectionData = &m_ShaderReflectionData,
						.Buffers = { m_ShaderUniformBufferData.data(), m_ShaderUniformBufferData.size() },
						.TextureAssets = { m_ShaderUniformTextureData.data(), m_ShaderUniformTextureData.size() },
					});

                    m_ShaderNeedsReimport = false;
				}

				if (m_ShaderBindGroupNeedsReimport)
				{
					editorAssetManager->ReloadAssetAsync<Shader>(m_Owner->m_SelectedAsset.Get(), &m_ShaderTask);
                    m_ShaderBindGroupNeedsReimport = false;
				}
			}
		}
		else
		{
			ImGui::PushStyleColor(ImGuiCol_Text, { 1.0f, 1.0f, 0.0f, 1.0f });
			ImGui::Text("Retrieving shader properties...");
			ImGui::PopStyleColor();
		}
	}

	void PropertiesPanel::DrawMaterialProperties(Asset* asset)
	{
		auto* editorAssetManager = (EditorAssetManager*)AssetManager::Instance;

		if (m_Owner->m_SelectedAsset.Get() != m_PreviouslySelectedAsset)
		{
			m_MaterialShaderNeedsReimport = true;
			m_MaterialShaderReflectionStarted = false;

			// If we changed selected material but the previous one is still loading wait until is finished.
			if (m_MaterialTaskStarted && !m_MaterialTask.Finished())
			{
				ImGui::PushStyleColor(ImGuiCol_Text, { 1.0f, 1.0f, 0.0f, 1.0f });
				ImGui::Text("Loading material asset...");
				ImGui::PopStyleColor();

				m_PreviousMaterialTaskStillRunning = true;

				return;
			}
			else
			{
				m_PreviousMaterialTaskStillRunning = false;
				m_MaterialTaskStarted = false;
				m_MaterialTask.ResourceHandle = {};
			}
		}

		if (m_PreviousMaterialTaskStillRunning)
		{
			if (m_MaterialTaskStarted && !m_MaterialTask.Finished())
			{
				ImGui::PushStyleColor(ImGuiCol_Text, { 1.0f, 1.0f, 0.0f, 1.0f });
				ImGui::Text("Loading material asset...");
				ImGui::PopStyleColor();

				return;
			}

			m_PreviousMaterialTaskStillRunning = false;
			m_MaterialTaskStarted = false;
			m_MaterialTask.ResourceHandle = {};
		}

		if (!m_MaterialTask.ResourceHandle.IsValid() && !m_MaterialTaskStarted)
		{
			AssetManager::Instance->GetAssetAsync<Material>(m_Owner->m_SelectedAsset.Get(), &m_MaterialTask, &m_MaterialTaskCtx);
			m_MaterialTaskStarted = true;
		}

		// Prevent continuation of the logic until the material task has finished.
		if (!m_MaterialTask.Finished())
		{
			ImGui::PushStyleColor(ImGuiCol_Text, { 1.0f, 1.0f, 0.0f, 1.0f });
			ImGui::Text("Loading material asset...");
			ImGui::PopStyleColor();
			return;
		}

		if (!m_MaterialTask.ResourceHandle.IsValid())
		{
			HBL2_CORE_ERROR("Failed to load material asset!");
			ImGui::PushStyleColor(ImGuiCol_Text, { 1.0f, 0.0f, 0.0f, 1.0f });
			ImGui::Text("Failed to load material asset!");
			ImGui::PopStyleColor();
			return;
		}

		Material* mat = ResourceManager::Instance->GetMaterial(m_MaterialTask.ResourceHandle);

		if (mat == nullptr)
		{
			return;
		}

		ImGui::Text(std::format("Name: {}", mat->DebugName).c_str());
		ImGui::NewLine();

		// Shader resource.
		{
			if (m_MaterialShaderNeedsReimport)
			{
				HBL2_CORE_ERROR("Shader reimport");

				m_MaterialShaderNeedsReimport = false;

				JobSystem::Get().Execute(m_MaterialShaderResourceCtx, [this, asset]()
                {
                    Asset* materialAsset = AssetManager::Instance->GetAssetMetadata(m_Owner->m_SelectedAsset.Get());

                    const auto& fileSystemPath = Project::GetAssetFileSystemPath(asset->FilePath);
                    const std::filesystem::path& materialPath = std::filesystem::exists(fileSystemPath) ? fileSystemPath : asset->FilePath;

                    // Open material file.
                    std::ifstream stream(materialPath);

                    if (!stream.is_open())
                    {
                        HBL2_CORE_ERROR("Material file not found: {0}", materialPath);
                    }
                    else
                    {
                        std::stringstream ss;
                        ss << stream.rdbuf();

                        YAML::Node data = YAML::Load(ss.str());
                        if (!data["Material"].IsDefined())
                        {
                            HBL2_CORE_TRACE("Material not found: {0}", ss.str());
                        }
                        else
                        {
                            auto materialProperties = data["Material"];
                            if (materialProperties)
                            {
                                // Get the shader path of the material in order to reflect on it.
                                m_CurrentShaderUUID = materialProperties["Shader"].as<UUID>();

                                m_MaterialShaderChanged = true;
                            }
                        }

                        stream.close();
                    }
                });
			}

			if (!JobSystem::Get().Busy(m_MaterialShaderResourceCtx))
			{
				static uint32_t shaderAssetHandlePacked = 0;
				shaderAssetHandlePacked = AssetManager::Instance->GetHandleFromUUID(m_CurrentShaderUUID).Pack();
				ImGui::InputScalar("Shader", ImGuiDataType_U32, (void*)(intptr_t*)&shaderAssetHandlePacked);

				Handle<Asset> shaderAssetHandle = Handle<Asset>::UnPack(shaderAssetHandlePacked);

				if (ImGui::BeginDragDropTarget())
				{
					if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("Content_Browser_Item_Shader"))
					{
						shaderAssetHandlePacked = *((uint32_t*)payload->Data);
						shaderAssetHandle = Handle<Asset>::UnPack(shaderAssetHandlePacked);

						Asset* shaderAsset = AssetManager::Instance->GetAssetMetadata(shaderAssetHandle);

						if (shaderAsset != nullptr)
						{
							m_CurrentShaderUUID = shaderAsset->UUID;
							m_MaterialBindGroupNeedsReimport = true;
							m_MaterialShaderChanged = true;
							m_MaterialShaderReflectionStarted = false;

							MaterialSerializer serializer(m_Owner->m_SelectedAsset.Get());
							serializer.SerializeShaderResourceAsset(shaderAssetHandle);
						}
					}

					ImGui::EndDragDropTarget();
				}
			}
		}

		// Shader variant properties.
		{
			ImGui::NewLine();
			ImGui::Text("Shader Variant Properties:");

			// Topology.
			{
				const char* options[] = { "Point List", "Line List", "Line Strip", "Triangle List", "Triangle Strip", "Triangle fan", "Patch List" };
				int currentItem = (int)mat->VariantHash.topology;

				if (ImGui::Combo("Topology", &currentItem, options, IM_ARRAYSIZE(options)))
				{
					mat->VariantHash.topology = (ShaderDescriptor::RenderPipeline::packed_size)(Topology)currentItem;
				}
			}

			// Polygon mode.
			{
				const char* options[] = { "Fill", "Line", "Point" };
				int currentItem = (int)mat->VariantHash.polygonMode;

				if (ImGui::Combo("Polygon Mode", &currentItem, options, IM_ARRAYSIZE(options)))
				{
					mat->VariantHash.polygonMode = (ShaderDescriptor::RenderPipeline::packed_size)(PolygonMode)currentItem;
				}
			}

			// Cull mode.
			{
				const char* options[] = { "None", "Front", "Back", "Front and Back" };
				int currentItem = (int)mat->VariantHash.cullMode;

				if (ImGui::Combo("Cull Mode", &currentItem, options, IM_ARRAYSIZE(options)))
				{
					mat->VariantHash.cullMode = (ShaderDescriptor::RenderPipeline::packed_size)(CullMode)currentItem;
				}
			}

			// Front face.
			{
				const char* options[] = { "Counter Clockwise", "Clockwise" };
				int currentItem = (int)mat->VariantHash.frontFace;

				if (ImGui::Combo("Front Face", &currentItem, options, IM_ARRAYSIZE(options)))
				{
					mat->VariantHash.frontFace = (ShaderDescriptor::RenderPipeline::packed_size)(FrontFace)currentItem;
				}
			}

			// Blend mode.
			{
				const char* options[] = { "Opaque", "Transparent" };
				int currentItem = mat->VariantHash.blendEnabled ? 1 : 0;

				if (ImGui::Combo("Blend Mode", &currentItem, options, IM_ARRAYSIZE(options)))
				{
					mat->VariantHash.blendEnabled = currentItem == 0 ? false : true;
				}
			}

			// Color output.
			bool colorOutput = mat->VariantHash.colorOutput != 0;
			if (ImGui::Checkbox("Color Output", &colorOutput))
			{
				mat->VariantHash.colorOutput = colorOutput ? 1 : 0;
			}

			// Depth enabled.
			bool depthEnabled = mat->VariantHash.depthEnabled != 0;
			if (ImGui::Checkbox("Depth", &depthEnabled))
			{
				mat->VariantHash.depthEnabled = depthEnabled ? 1 : 0;
			}

			// Depth test mode.
			{
				const char* options[] = { "Less", "Less Equal", "Greater", "Greater Equal", "Equal", "Not Equal", "Always", "Never" };
				int currentItem = (int)mat->VariantHash.depthCompare;

				if (ImGui::Combo("Depth Test", &currentItem, options, IM_ARRAYSIZE(options)))
				{
					mat->VariantHash.depthCompare = (ShaderDescriptor::RenderPipeline::packed_size)(Compare)currentItem;
				}
			}

			// Depth write mode.
			bool depthWrite = mat->VariantHash.depthWrite != 0;
			if (ImGui::Checkbox("Depth Write", &depthWrite))
			{
				mat->VariantHash.depthWrite = depthWrite ? 1 : 0;
			}

			// Stencil enabled.
			bool stencil = mat->VariantHash.stencilEnabled != 0;
			if (ImGui::Checkbox("Stencil", &stencil))
			{
				mat->VariantHash.stencilEnabled = stencil ? 1 : 0;
			}
		}

		// Shader uniform properties.
		ImGui::NewLine();
		ImGui::Text("Uniforms:");

		static Handle<Asset> shaderAssetHandle = {};

		if (m_MaterialShaderChanged)
		{
			HBL2_CORE_ERROR("Material reimport");

			m_MaterialShaderChanged = false;
			m_MaterialNeedsReimport = true;
			m_MaterialShaderReflectionStarted = true;

			m_ShaderReflectionData.Clear();

			JobSystem::Get().Execute(m_MaterialShaderReflectionCtx, [this, asset]()
            {
                Asset* materialAsset = AssetManager::Instance->GetAssetMetadata(m_Owner->m_SelectedAsset.Get());

                const auto& fileSystemPath = Project::GetAssetFileSystemPath(asset->FilePath);
                const std::filesystem::path& materialPath = std::filesystem::exists(fileSystemPath) ? fileSystemPath : asset->FilePath;

                // Open material file.
                std::ifstream stream(materialPath);

                if (!stream.is_open())
                {
                    HBL2_CORE_ERROR("Material file not found: {0}", materialPath);
                    return;
                }
                else
                {
                    std::stringstream ss;
                    ss << stream.rdbuf();

                    YAML::Node data = YAML::Load(ss.str());
                    if (!data["Material"].IsDefined())
                    {
                        HBL2_CORE_TRACE("Material not found: {0}", ss.str());
                        stream.close();
                        return;
                    }
                    else
                    {
                        auto materialProperties = data["Material"];
                        if (materialProperties)
                        {
                            // Clear uniform buffer data.
                            for (auto& data : m_ShaderUniformBufferData)
                            {
                                data.clear();
                            }
                            std::memset(m_ShaderUniformTextureData.data(), 0, sizeof(uint32_t) * m_ShaderUniformTextureData.size());

                            // Get the shader path of the material in order to reflect on it.
                            UUID shaderUUID = materialProperties["Shader"].as<UUID>();

                            shaderAssetHandle = AssetManager::Instance->GetHandleFromUUID(shaderUUID);
                            Asset* shaderAsset = AssetManager::Instance->GetAssetMetadata(shaderAssetHandle);

                            if (shaderAsset == nullptr)
                            {
                                HBL2_CORE_WARN("Shader with UUID: {0}, of material: {1}, not found!", shaderUUID, materialPath);
                                stream.close();
                                return;
                            }

                            const auto& shaderFileSystemPath = Project::GetAssetFileSystemPath(shaderAsset->FilePath);
                            const std::filesystem::path& shaderPath = std::filesystem::exists(shaderFileSystemPath) ? shaderFileSystemPath : shaderAsset->FilePath;

                            // Reflect.
                            ShaderUtilities::Get().Reflect(shaderPath.string(), &m_ShaderReflectionData, true);

                            // Retrieve new uniform buffer data.
                            for (const auto& descriptorSet : m_ShaderReflectionData.descriptorSets)
                            {
                                if (descriptorSet.set != 2)
                                {
                                    continue;
                                }

                                m_ShaderUniformBufferSize = 0;
                                m_ShaderUniformTextureSize = 0;

                                for (const auto& b : descriptorSet.bindings)
                                {
                                    if (b.type == ShaderResourceType::UniformBuffer || b.type == ShaderResourceType::UniformBufferDynamicOffset)
                                    {
                                        auto& uniformBufferBytes = m_ShaderUniformBufferData[m_ShaderUniformBufferSize++];
                                        uniformBufferBytes.resize(b.size);

                                        const auto& bufferProp = materialProperties["BindGroup"][b.name];

                                        if (bufferProp.IsDefined())
                                        {
                                            for (const auto& m : b.members)
                                            {
                                                const auto& memberProp = bufferProp[m.name];

                                                if (!memberProp.IsDefined())
                                                {
                                                    continue;
                                                }

                                                uint8_t* memberPtr = uniformBufferBytes.data() + m.offset;

                                                switch (m.typeInfo.base)
                                                {
                                                case MemberBaseType::Float:
                                                {
                                                    if (m.typeInfo.isArray)
                                                    {
                                                        const uint32_t stride = m.typeInfo.arrayCount > 0 ? m.size / m.typeInfo.arrayCount : 0;

                                                        for (uint32_t i = 0; i < m.typeInfo.arrayCount; ++i)
                                                        {
                                                            if (!memberProp[i].IsDefined())
                                                            {
                                                                continue;
                                                            }

                                                            float* f = reinterpret_cast<float*>(memberPtr + i * stride);

                                                            if (m.typeInfo.cols == 1)
                                                            {
                                                                *f = memberProp[i].as<float>();
                                                            }
                                                            else if (m.typeInfo.cols == 2)
                                                            {
                                                                const glm::vec2& vec2 = memberProp[i].as<glm::vec2>();

                                                                f[0] = vec2.x;
                                                                f[1] = vec2.y;
                                                            }
                                                            else if (m.typeInfo.cols == 3)
                                                            {
                                                                const glm::vec3& vec3 = memberProp[i].as<glm::vec3>();

                                                                f[0] = vec3.x;
                                                                f[1] = vec3.y;
                                                                f[2] = vec3.z;
                                                            }
                                                            else if (m.typeInfo.cols == 4)
                                                            {
                                                                const glm::vec4& vec4 = memberProp[i].as<glm::vec4>();

                                                                f[0] = vec4.x;
                                                                f[1] = vec4.y;
                                                                f[2] = vec4.z;
                                                                f[3] = vec4.w;
                                                            }
                                                        }
                                                    }
                                                    else
                                                    {
                                                        float* f = reinterpret_cast<float*>(memberPtr);

                                                        if (m.typeInfo.cols == 1)
                                                        {
                                                            *f = memberProp.as<float>();
                                                        }
                                                        else if (m.typeInfo.cols == 2)
                                                        {
                                                            const glm::vec2& vec2 = memberProp.as<glm::vec2>();

                                                            f[0] = vec2.x;
                                                            f[1] = vec2.y;
                                                        }
                                                        else if (m.typeInfo.cols == 3)
                                                        {
                                                            const glm::vec3& vec3 = memberProp.as<glm::vec3>();

                                                            f[0] = vec3.x;
                                                            f[1] = vec3.y;
                                                            f[2] = vec3.z;
                                                        }
                                                        else if (m.typeInfo.cols == 4)
                                                        {
                                                            const glm::vec4& vec4 = memberProp.as<glm::vec4>();

                                                            f[0] = vec4.x;
                                                            f[1] = vec4.y;
                                                            f[2] = vec4.z;
                                                            f[3] = vec4.w;
                                                        }
                                                    }
                                                    break;
                                                }
                                                }
                                            }
                                        }
                                    }
                                    else if (b.type == ShaderResourceType::SampledTexture || b.type == ShaderResourceType::CombinedTextureSampler || b.type == ShaderResourceType::StorageTexture)
                                    {
                                        const auto& textureProp = materialProperties["BindGroup"][b.name];

                                        if (textureProp.IsDefined())
                                        {
                                            UUID textureMapUUID = textureProp.as<UUID>();

                                            auto handle = AssetManager::Instance->GetAsset<Texture>(textureMapUUID);
                                            auto assetHandle = AssetManager::Instance->GetHandleFromUUID(textureMapUUID);

                                            m_ShaderUniformTextureData[m_ShaderUniformTextureSize++] = assetHandle.Pack();
                                        }
                                    }
                                }
                            }
                        }
                    }

                    stream.close();
                }
            });
		}

		if (!JobSystem::Get().Busy(m_MaterialShaderReflectionCtx) && m_MaterialShaderReflectionStarted)
		{
			for (const auto& descriptorSet : m_ShaderReflectionData.descriptorSets)
			{
				if (descriptorSet.set != 2)
				{
					continue;
				}

				m_ShaderUniformBufferSize = 0;
				m_ShaderUniformTextureSize = 0;

				for (const auto& b : descriptorSet.bindings)
				{
					if (b.type == ShaderResourceType::UniformBuffer || b.type == ShaderResourceType::UniformBufferDynamicOffset)
					{
						auto& uniformBufferBytes = m_ShaderUniformBufferData[m_ShaderUniformBufferSize];

						if (uniformBufferBytes.size() == 0)
						{
							m_ShaderUniformBufferSize++;
							continue;
						}

						ImGui::Text(b.name.c_str());

						bool dirty = false;
						uint32_t memberIndex = 0;

						for (const auto& m : b.members)
						{
							uint8_t* memberPtr = uniformBufferBytes.data() + m.offset;
							static std::vector<uint32_t> enableColorEdit(b.members.size(), 0);

							switch (m.typeInfo.base)
							{
							case MemberBaseType::Float:
							{
								if (m.typeInfo.isArray)
								{
									const uint32_t stride = m.typeInfo.arrayCount > 0 ? m.size / m.typeInfo.arrayCount : 0;

									for (uint32_t i = 0; i < m.typeInfo.arrayCount; ++i)
									{
										float* f = reinterpret_cast<float*>(memberPtr + i * stride);
										const std::string label = m.name + "[" + std::to_string(i) + "]";

										if (m.typeInfo.cols == 1)
										{
											dirty |= ImGui::InputFloat(label.c_str(), f, 0.f, 0.f, "%.5f");
										}
										else if (m.typeInfo.cols == 2)
										{
											dirty |= ImGui::InputFloat2(label.c_str(), f, "%.5f");
										}
										else if (m.typeInfo.cols == 3)
										{
											if (enableColorEdit[memberIndex])
											{
												dirty |= ImGui::ColorEdit3(label.c_str(), f, ImGuiColorEditFlags_DefaultOptions_);
											}
											else
											{
												dirty |= ImGui::InputFloat3(label.c_str(), f, "%.5f");
											}
											ImGui::SameLine();
											ImGui::Checkbox(std::string("##" + label).c_str(), (bool*)&enableColorEdit[memberIndex]);
											if (ImGui::BeginItemTooltip())
											{
												ImGui::Text("Enable / Disable color edit mode");
												ImGui::EndTooltip();
											}
										}
										else if (m.typeInfo.cols == 4)
										{
											if (enableColorEdit[memberIndex])
											{
												dirty |= ImGui::ColorEdit4(label.c_str(), f, ImGuiColorEditFlags_DefaultOptions_);
											}
											else
											{
												dirty |= ImGui::InputFloat4(label.c_str(), f, "%.5f");
											}
											ImGui::SameLine();
											ImGui::Checkbox(std::string("##" + label).c_str(), (bool*)&enableColorEdit[memberIndex]);
											if (ImGui::BeginItemTooltip())
											{
												ImGui::Text("Enable / Disable color edit mode");
												ImGui::EndTooltip();
											}
										}
									}
								}
								else
								{
									float* f = reinterpret_cast<float*>(memberPtr);

									if (m.typeInfo.cols == 1)
									{
										dirty |= ImGui::InputFloat(m.name.c_str(), f, 0.f, 0.f, "%.5f");
									}
									else if (m.typeInfo.cols == 2)
									{
										dirty |= ImGui::InputFloat2(m.name.c_str(), f, "%.5f");
									}
									else if (m.typeInfo.cols == 3)
									{
										if (enableColorEdit[memberIndex])
										{
											dirty |= ImGui::ColorEdit3(m.name.c_str(), f, ImGuiColorEditFlags_DefaultOptions_);
										}
										else
										{
											dirty |= ImGui::InputFloat3(m.name.c_str(), f, "%.5f");
										}
										ImGui::SameLine();
										ImGui::Checkbox(std::string("##" + m.name).c_str(), (bool*)&enableColorEdit[memberIndex]);
										if (ImGui::BeginItemTooltip())
										{
											ImGui::Text("Enable / Disable color edit mode");
											ImGui::EndTooltip();
										}
									}
									else if (m.typeInfo.cols == 4)
									{
										if (enableColorEdit[memberIndex])
										{
											dirty |= ImGui::ColorEdit4(m.name.c_str(), f, ImGuiColorEditFlags_DefaultOptions_);
										}
										else
										{
											dirty |= ImGui::InputFloat4(m.name.c_str(), f, "%.5f");
										}
										ImGui::SameLine();
										ImGui::Checkbox(std::string("##" + m.name).c_str(), (bool*)&enableColorEdit[memberIndex]);
										if (ImGui::BeginItemTooltip())
										{
											ImGui::Text("Enable / Disable color edit mode");
											ImGui::EndTooltip();
										}
									}
								}
								break;
							}
							}

							memberIndex++;
						}

						if (dirty)
						{
							mat->SetBuffer(m_ShaderUniformBufferSize, uniformBufferBytes.data());
							m_MaterialNeedsReimport = true;
						}

						m_ShaderUniformBufferSize++;
					}
					else if (b.type == ShaderResourceType::SampledTexture || b.type == ShaderResourceType::CombinedTextureSampler || b.type == ShaderResourceType::StorageTexture)
					{
						auto& userMapHandlePacked = m_ShaderUniformTextureData[m_ShaderUniformTextureSize++];

						ImGui::InputScalar(b.name.c_str(), ImGuiDataType_U32, (void*)(intptr_t*)&userMapHandlePacked);

						Handle<Asset> userMapAssetHandle = Handle<Asset>::UnPack(userMapHandlePacked);

						if (!m_MaterialBindGroupNeedsReimport && !AssetManager::Instance->IsAssetLoaded(userMapAssetHandle))
						{
							AssetManager::Instance->GetAssetAsync<Texture>(userMapAssetHandle, &m_MaterialTextureLoadingCtx);
						}

						if (ImGui::BeginDragDropTarget())
						{
							if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("Content_Browser_Item_Texture"))
							{
								userMapHandlePacked = *((uint32_t*)payload->Data);
								userMapAssetHandle = Handle<Asset>::UnPack(userMapHandlePacked);

								if (userMapAssetHandle.IsValid())
								{
									TextureUtilities::Get().CreateAssetMetadataFile(userMapAssetHandle);
								}

								AssetManager::Instance->GetAssetAsync<Texture>(userMapAssetHandle, &m_MaterialTextureLoadingCtx);

								m_MaterialBindGroupNeedsReimport = true;
							}

							ImGui::EndDragDropTarget();
						}
					}
				}
			}

			if (!JobSystem::Get().Busy(m_MaterialTextureLoadingCtx))
			{
				if (m_MaterialNeedsReimport || m_MaterialBindGroupNeedsReimport)
				{
					MaterialSerializer serializer(m_Owner->m_SelectedAsset.Get());
					serializer.Serialize({
						.ShaderAssetHandle = shaderAssetHandle,
						.VariantHash = mat->VariantHash,
						.ReflectionData = &m_ShaderReflectionData,
						.Buffers = { m_ShaderUniformBufferData.data(), m_ShaderUniformBufferData.size() },
						.TextureAssets = { m_ShaderUniformTextureData.data(), m_ShaderUniformTextureData.size() },
					});

					m_MaterialNeedsReimport = false;
				}

				if (m_MaterialBindGroupNeedsReimport)
				{
					editorAssetManager->ReloadAssetAsync<Material>(m_Owner->m_SelectedAsset.Get(), &m_MaterialTask);
					m_MaterialBindGroupNeedsReimport = false;
				}
			}

			// Shader Constants.
			ImGui::NewLine();
			ImGui::Text("Shader Specialization Constants:");

			if (m_ShaderReflectionData.specializationConstants.size() == 0)
			{
				ImGui::Text(" - ");
			}
			else
			{
				uint32_t specializationConstantId = 0;

				for (auto& sc : m_ShaderReflectionData.specializationConstants)
				{
					bool shaderConstantBool = GetVariantShaderConstantValueFromIndex(mat->VariantHash, specializationConstantId) != 0;
					if (ImGui::Checkbox(sc.name.c_str(), &shaderConstantBool))
					{
						SyncVariantWithSpecializationConstant(specializationConstantId, shaderConstantBool, mat->VariantHash);
					}
					specializationConstantId++;
				}
			}
		}
	}

	void PropertiesPanel::DrawTextureProperties(Asset* asset)
	{
		auto* editorAssetManager = (EditorAssetManager*)AssetManager::Instance;

		m_UseDefaultSaveButton = false;

		// If selected texture changed update settings and reset flags.
		if (m_Owner->m_SelectedAsset.Get() != m_PreviouslySelectedAsset)
		{
			m_ReimportTexture = false;
			m_UpdateTexture = false;

			m_TextureSettings = TextureUtilities::Get().DeserializeAssetMetadataFile(m_Owner->m_SelectedAsset.Get());
		}

		if (ImGui::Checkbox("Flip", &m_TextureSettings.Flip))
		{
			m_IsAssetDirty = true;
			m_UpdateTexture = true;
		}

		ImGui::Text("Compression");
		const ImGuiTreeNodeFlags treeNodeFlags = ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_Framed | ImGuiTreeNodeFlags_FramePadding | ImGuiTreeNodeFlags_AllowOverlap;

		const char* platforms[] = { "Windows", "Mac", "Linux", "Web" };

		for (int i = 0; i < IM_ARRAYSIZE(platforms); i++)
		{
			Platform platform = (Platform)i;

			ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2{ 4, 4 });
			bool opened = ImGui::TreeNodeEx((void*)(133769420690 + i), treeNodeFlags, platforms[i]);
			ImGui::PopStyleVar();

			if (opened)
			{
				// Encoder.
				{
					StaticDArray<const char*, 3> compressionMethods;
					auto supportedCompressionMethods = PlatformManager::Instance->GetSupportedCompressionMethods(platform);

					if (supportedCompressionMethods.IsSet(CompressionMethod::NONE))
					{
						compressionMethods.push_back("None");
					}

					if (supportedCompressionMethods.IsSet(CompressionMethod::BASISU))
					{
						compressionMethods.push_back("BasisU");
					}

					if (supportedCompressionMethods.IsSet(CompressionMethod::ASTC))
					{
						compressionMethods.push_back("Astc");
					}

					if (ImGui::Combo("Method", (int*)&m_TextureSettings.PlatformCompressionMethod[i], compressionMethods.data(), compressionMethods.size()))
					{
						m_IsAssetDirty = true;
						m_ReimportTexture = true;
					}
				}

				// Format.
				{
					if (m_TextureSettings.PlatformCompressionMethod[i] == CompressionMethod::BASISU)
					{
						StaticDArray<Format, 7> transcodingFormats;
						StaticDArray<const char*, 7> transcodingFormatLabels;

						auto supportedTranscodingFormats = PlatformManager::Instance->GetSupportedTranscodingFormats(platform);

						if (supportedTranscodingFormats.IsSet(Format::BC1_RGB_SRGB))
						{
							transcodingFormats.push_back(Format::BC1_RGB_SRGB);
							transcodingFormatLabels.push_back("BC1_RGB");
						}

						if (supportedTranscodingFormats.IsSet(Format::BC3_SRGB))
						{
							transcodingFormats.push_back(Format::BC3_SRGB);
							transcodingFormatLabels.push_back("BC3");
						}

						if (supportedTranscodingFormats.IsSet(Format::BC4_R_UNORM))
						{
							transcodingFormats.push_back(Format::BC4_R_UNORM);
							transcodingFormatLabels.push_back("BC4_R");
						}

						if (supportedTranscodingFormats.IsSet(Format::BC5_RG_UNORM))
						{
							transcodingFormats.push_back(Format::BC5_RG_UNORM);
							transcodingFormatLabels.push_back("BC5_RG");
						}

						if (supportedTranscodingFormats.IsSet(Format::BC7_SRGB))
						{
							transcodingFormats.push_back(Format::BC7_SRGB);
							transcodingFormatLabels.push_back("BC7");
						}

						if (supportedTranscodingFormats.IsSet(Format::BC6H_UF))
						{
							transcodingFormats.push_back(Format::BC6H_UF);
							transcodingFormatLabels.push_back("BC6H");
						}

						if (supportedTranscodingFormats.IsSet(Format::ASTC_4x4_SRGB))
						{
							transcodingFormats.push_back(Format::ASTC_4x4_SRGB);
							transcodingFormatLabels.push_back("ASTC_4x4");
						}

						bool newFormatSet = false;
						m_CurrentCompressionFormatItem[i] = 0;

						for (int j = 0; j < transcodingFormats.size(); j++)
						{
							if (transcodingFormats[j] == m_TextureSettings.PlatformCompressionFormat[i])
							{
								m_CurrentCompressionFormatItem[i] = j;
								newFormatSet = true;
								break;
							}
						}

						m_TextureSettings.PlatformCompressionFormat[i] = transcodingFormats[m_CurrentCompressionFormatItem[i]];

						if (!newFormatSet)
						{
							m_IsAssetDirty = true;
							m_ReimportTexture = true;
						}

						if (ImGui::Combo("Format", &m_CurrentCompressionFormatItem[i], transcodingFormatLabels.data(), transcodingFormatLabels.size()))
						{
							m_IsAssetDirty = true;
							m_ReimportTexture = true;
							m_TextureSettings.PlatformCompressionFormat[i] = transcodingFormats[m_CurrentCompressionFormatItem[i]];
						}
					}
					else if (m_TextureSettings.PlatformCompressionMethod[i] == CompressionMethod::ASTC)
					{
						StaticDArray<Format, 6> astcFormats;
						StaticDArray<const char*, 6> astcFormatLabels;

						auto supportedTranscodingFormats = PlatformManager::Instance->GetSupportedCompressionFormats(platform);

						if (supportedTranscodingFormats.IsSet(Format::ASTC_4x4_SRGB))
						{
							astcFormats.push_back(Format::ASTC_4x4_SRGB);
							astcFormatLabels.push_back("ASTC_4x4");
						}

						if (supportedTranscodingFormats.IsSet(Format::ASTC_5x5_SRGB))
						{
							astcFormats.push_back(Format::ASTC_5x5_SRGB);
							astcFormatLabels.push_back("ASTC_5x5");
						}

						if (supportedTranscodingFormats.IsSet(Format::ASTC_6x6_SRGB))
						{
							astcFormats.push_back(Format::ASTC_6x6_SRGB);
							astcFormatLabels.push_back("ASTC_6x6");
						}

						if (supportedTranscodingFormats.IsSet(Format::ASTC_8x8_SRGB))
						{
							astcFormats.push_back(Format::ASTC_8x8_SRGB);
							astcFormatLabels.push_back("ASTC_8x8");
						}

						if (supportedTranscodingFormats.IsSet(Format::ASTC_10x10_SRGB))
						{
							astcFormats.push_back(Format::ASTC_10x10_SRGB);
							astcFormatLabels.push_back("ASTC_10x10");
						}

						if (supportedTranscodingFormats.IsSet(Format::ASTC_12x12_SRGB))
						{
							astcFormats.push_back(Format::ASTC_12x12_SRGB);
							astcFormatLabels.push_back("ASTC_12x12");
						}

						bool newFormatSet = false;
						m_CurrentCompressionFormatItem[i] = 0;

						for (int j = 0; j < astcFormats.size(); j++)
						{
							if (astcFormats[j] == m_TextureSettings.PlatformCompressionFormat[i])
							{
								m_CurrentCompressionFormatItem[i] = j;
								newFormatSet = true;
								break;
							}
						}

						m_TextureSettings.PlatformCompressionFormat[i] = astcFormats[m_CurrentCompressionFormatItem[i]];

						if (!newFormatSet)
						{
							m_IsAssetDirty = true;
							m_ReimportTexture = true;
						}

						if (ImGui::Combo("Format", &m_CurrentCompressionFormatItem[i], astcFormatLabels.data(), astcFormatLabels.size()))
						{
							m_IsAssetDirty = true;
							m_ReimportTexture = true;
							m_TextureSettings.PlatformCompressionFormat[i] = astcFormats[m_CurrentCompressionFormatItem[i]];
						}
					}
				}

				// Quality level.
				{
					if (m_TextureSettings.PlatformCompressionMethod[i] != CompressionMethod::NONE)
					{
						const char* options[] = { "Fastest", "Fast", "Medium", "Thorough", "Exhuastive" };

						if (ImGui::Combo("Quality Level", (int*)&m_TextureSettings.PlatformCompressionQuality[i], options, IM_ARRAYSIZE(options)))
						{
							m_IsAssetDirty = true;
							m_UpdateTexture = true;
						}
					}
				}

				ImGui::TreePop();
			}
		}

		if (ImGui::Button("Save"))
		{
			if (m_IsAssetDirty)
			{
				TextureUtilities::Get().SerializeAssetMetadataFile(m_Owner->m_SelectedAsset.Get(), m_TextureSettings);
			}

			m_IsAssetDirty = false;
		}

		ImGui::SameLine();

		ImGui::BeginDisabled(!m_ReimportTexture && !m_UpdateTexture);
				
		if (ImGui::Button("Apply"))
		{
			if (m_ReimportTexture)
			{
				editorAssetManager->ReloadAssetAsync<Texture>(m_Owner->m_SelectedAsset.Get());
			}
			else if (m_UpdateTexture)
			{
				editorAssetManager->SaveAssetAsync(m_Owner->m_SelectedAsset.Get());
			}

			m_ReimportTexture = false;
			m_UpdateTexture = false;
		}

		ImGui::EndDisabled();
	}

	void PropertiesPanel::DrawSceneProperties(Asset* asset)
	{
		auto* editorAssetManager = (EditorAssetManager*)AssetManager::Instance;
		
		m_UseDefaultSaveButton = false;

		// If selected prefab changed update settings and reset flags.
		if (m_Owner->m_SelectedAsset.Get() != m_PreviouslySelectedAsset)
		{
			m_SceneDescriptor = DeserializeSceneAssetMetadataFile(m_Owner->m_SelectedAsset.Get());
		}

		m_IsAssetDirty |= ImGui::InputInt("MaxEntities", (int*)&m_SceneDescriptor.maxEntities, 4096, 4096);
		m_IsAssetDirty |= ImGui::InputInt("MaxComponents", (int*)&m_SceneDescriptor.maxComponents);
		m_IsAssetDirty |= ImGui::InputInt("MaxSystems", (int*)&m_SceneDescriptor.maxSystems);
		m_IsAssetDirty |= ImGui::InputInt("MaxJobsPerSystem", (int*)&m_SceneDescriptor.maxJobsPerSystem);
		m_IsAssetDirty |= ImGui::InputInt("MaxStructuralCommandsPerFramePerThread", (int*)&m_SceneDescriptor.maxStructuralCommandsPerFramePerThread);
		m_IsAssetDirty |= ImGui::Checkbox("UseStructuralCommandBuffer", &m_SceneDescriptor.useStructuralCommandBuffer);

		if (ImGui::Button("Save"))
		{
			if (m_IsAssetDirty)
			{
				SerializeSceneAssetMetadataFile(m_Owner->m_SelectedAsset.Get(), m_SceneDescriptor);
			}

			m_IsAssetDirty = false;
		}
	}

	void PropertiesPanel::DrawPrefabProperties(Asset* asset)
	{
		auto* editorAssetManager = (EditorAssetManager*)AssetManager::Instance;

		m_UseDefaultSaveButton = false;

		// If selected prefab changed update settings and reset flags.
		if (m_Owner->m_SelectedAsset.Get() != m_PreviouslySelectedAsset)
		{
			m_PrefabDescriptor = PrefabUtilities::Get().DeserializeAssetMetadataFile(m_Owner->m_SelectedAsset.Get());
		}

		if (ImGui::InputInt("MaxEntities", (int*)&m_PrefabDescriptor.maxEntities, 4096))
		{
			m_IsAssetDirty = true;
			m_ReimportPrefab = true;
		}
		
		if (ImGui::InputInt("MaxComponents", (int*)&m_PrefabDescriptor.maxComponents))
		{
			m_IsAssetDirty = true;
			m_ReimportPrefab = true;
		}

		if (ImGui::Button("Save"))
		{
			if (m_IsAssetDirty)
			{
				PrefabUtilities::Get().SerializeAssetMetadataFile(m_Owner->m_SelectedAsset.Get(), m_PrefabDescriptor);
			}

			m_IsAssetDirty = false;
		}

		ImGui::SameLine();

		ImGui::BeginDisabled(!m_ReimportPrefab);

		if (ImGui::Button("Apply"))
		{
			if (m_ReimportPrefab)
			{
				editorAssetManager->ReloadAssetAsync<Prefab>(m_Owner->m_SelectedAsset.Get());
			}

			m_ReimportPrefab = false;
		}

		ImGui::EndDisabled();
	}

	void PropertiesPanel::DrawSoundProperties(Asset* asset)
	{
		Handle<Sound> handle = AssetManager::Instance->GetAsset<Sound>(m_Owner->m_SelectedAsset.Get());
		Sound* sound = ResourceManager::Instance->GetSound(handle);

		if (sound == nullptr)
		{
			return;
		}

		ImGui::Text(std::format("Name: {}", sound->Name).c_str());
	}
	
	void PropertiesPanel::DrawMeshProperties(Asset* asset)
	{
		auto* editorAssetManager = (EditorAssetManager*)AssetManager::Instance;

		m_UseDefaultSaveButton = false;

		// If selected mesh changed update settings and reset flags.
		if (m_Owner->m_SelectedAsset.Get() != m_PreviouslySelectedAsset)
		{
			m_ReimportMesh = false;

			MeshSerializer serializer(m_Owner->m_SelectedAsset.Get());
			m_MeshSettings = serializer.DeserializeMetadata();
		}

        if (ImGui::Checkbox("Preserve Hierachy", &m_MeshSettings.PreserveHierachy))
        {
            m_IsAssetDirty = true;
            m_ReimportMesh = true;
        }

		if (ImGui::Checkbox("Generate Colliders", &m_MeshSettings.GenerateColliders))
		{
			m_IsAssetDirty = true;
			m_ReimportMesh = true;
		}

		if (ImGui::Checkbox("Reimport Textures on Reload", &m_MeshSettings.ReimportTexturesOnReload))
		{
			m_IsAssetDirty = true;
			m_ReimportMesh = true;
		}

		if (ImGui::Button("Save"))
		{
			if (m_IsAssetDirty)
			{
				MeshSerializer serializer(m_Owner->m_SelectedAsset.Get());
				serializer.SerializeMetadata(m_MeshSettings);
			}

			m_IsAssetDirty = false;
		}

		ImGui::SameLine();

		ImGui::BeginDisabled(!m_ReimportMesh);

		if (ImGui::Button("Apply"))
		{
			if (m_ReimportMesh)
			{
				editorAssetManager->ReloadAssetAsync<Mesh>(m_Owner->m_SelectedAsset.Get());
			}

			m_ReimportMesh = false;
		}

		ImGui::EndDisabled();
	}

	void PropertiesPanel::DrawScriptProperties(Asset * asset)
	{

	}
}
