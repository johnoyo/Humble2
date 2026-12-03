#include "Types.h"

#include "ResourceManager.h"
#include "Renderer/Renderer.h"
#include "Asset/AssetManager.h"

namespace HBL2
{
	Mesh::Mesh(const MeshDescriptor&& desc)
	{
		Reimport(std::forward<const MeshDescriptor>(desc));
	}

	Mesh::Mesh(const MeshDescriptorEx&& desc)
	{
		Reimport(std::forward<const MeshDescriptorEx>(desc));
	}

	bool Mesh::IsEmpty()
	{
		return !m_HasItems.load(std::memory_order_acquire);
	}

	void Mesh::MarkAsEmpty()
	{
		m_HasItems.store(false, std::memory_order_release);
	}

	void Mesh::Reimport(const MeshDescriptor&& desc)
	{
		Meshes.clear();
		DebugName = desc.debugName;

		uint32_t* indeces = (uint32_t*)desc.indeces.data();
		uint32_t indecesCount = uint32_t(desc.indeces.size());

		float* vertices = (float*)desc.vertices.data();
		uint32_t verticesCount = uint32_t(desc.vertices.size());

		Handle<Buffer> indexBufferHandle = ResourceManager::Instance->CreateBuffer({
			.debugName = "terrain-index-buffer",
			.usage = BufferUsage::INDEX,
			.byteSize = (uint32_t)sizeof(uint32_t) * indecesCount,
			.initialData = indeces,
		});

		Handle<Buffer> vertexBufferHandle = ResourceManager::Instance->CreateBuffer({
			.debugName = "terrain-vertex-buffer",
			.usage = BufferUsage::VERTEX,
			.byteSize = (uint32_t)sizeof(float) * verticesCount,
			.initialData = vertices,
		});

		Meshes.emplace_back(MeshPartDescriptor{
			.debugName = "mesh-part",
			.subMeshes = {
				{
					.indexCount = indecesCount,
					.vertexOffset = 0,
					.vertexCount = verticesCount,
				}
			},
			.indexBuffer = indexBufferHandle,
			.vertexBuffers = { vertexBufferHandle },
		});

		for (const MeshPart& meshPart : Meshes)
		{
			Extents.Min.x = glm::min(meshPart.Extents.Min.x, Extents.Min.x);
			Extents.Min.y = glm::min(meshPart.Extents.Min.y, Extents.Min.y);
			Extents.Min.z = glm::min(meshPart.Extents.Min.z, Extents.Min.z);

			Extents.Max.x = glm::max(meshPart.Extents.Max.x, Extents.Max.x);
			Extents.Max.y = glm::max(meshPart.Extents.Max.y, Extents.Max.y);
			Extents.Max.z = glm::max(meshPart.Extents.Max.z, Extents.Max.z);
		}

		m_HasItems.store(true, std::memory_order_release);
	}

	void Mesh::Reimport(const MeshDescriptorEx&& desc)
	{
		Meshes.clear();
		DebugName = desc.debugName;

		for (const MeshPartDescriptor& meshPartDescriptor : desc.meshes)
		{
			Meshes.emplace_back(std::forward<const MeshPartDescriptor>(meshPartDescriptor));
		}

		for (const MeshPart& meshPart : Meshes)
		{
			Extents.Min.x = glm::min(meshPart.Extents.Min.x, Extents.Min.x);
			Extents.Min.y = glm::min(meshPart.Extents.Min.y, Extents.Min.y);
			Extents.Min.z = glm::min(meshPart.Extents.Min.z, Extents.Min.z);

			Extents.Max.x = glm::max(meshPart.Extents.Max.x, Extents.Max.x);
			Extents.Max.y = glm::max(meshPart.Extents.Max.y, Extents.Max.y);
			Extents.Max.z = glm::max(meshPart.Extents.Max.z, Extents.Max.z);
		}

		for (const auto animationClip : desc.animationClips)
		{
			AnimationClips.push_back(animationClip);
		}

		Skeleton = desc.skeleton;

		m_HasItems.store(true, std::memory_order_release);
	}

	Material::Material(const MaterialDescriptor&& desc)
	{
		Reimport(std::forward<const MaterialDescriptor>(desc));
	}

	Material::Material(const MaterialDescriptorAlt&& desc)
	{
		Reimport(std::forward<const MaterialDescriptorAlt>(desc));
	}

	void Material::Reimport(const MaterialDescriptor&& desc)
	{
		DebugName = desc.debugName;
		ShaderAsset = desc.shaderAsset;
		DrawBindGroup = desc.drawBindGroup;
		MaterialBindGroup = desc.materialBindGroup;
	}

	void Material::Reimport(const MaterialDescriptorAlt&& desc)
	{
		Handle<Asset> shaderAsset = AssetManager::Instance->CreateMemoryOnlyAsset({
			.debugName = "material-shader-asset",
			.type = AssetType::Shader,
			.packedAssetResourceHandle = desc.shader.Pack(),
		});

		DebugName = desc.debugName;
		ShaderAsset = shaderAsset;
		DrawBindGroup = desc.drawBindGroup;
		MaterialBindGroup = desc.materialBindGroup;
	}

	void Material::SetGlobalShaderBuffer(uint32_t index, void* userData) const
	{
		Handle<Shader> shader = AssetManager::Instance->GetAsset<Shader>(ShaderAsset.Get());

		Handle<BindGroup> shaderBindGroup = ResourceManager::Instance->GetShaderGlobalBindGroup(shader);
		ResourceManager::Instance->SetBufferData(shaderBindGroup, index, userData);

		// Submit to render thread, to avoid modifying the data while the render thread renders the previous frame.
		Renderer::Instance->Submit([shader, index]()
		{
			Handle<BindGroup> shaderBindGroup = ResourceManager::Instance->GetShaderGlobalBindGroup(shader);
			ResourceManager::Instance->MapBufferData(shaderBindGroup, index);
		});
	}

	void Material::SetBuffer(uint32_t index, void* userData) const
	{
		ResourceManager::Instance->SetBufferData(MaterialBindGroup.Get(), index, userData);

		// Submit to render thread, to avoid modifying the data while the render thread renders the previous frame.
		Renderer::Instance->Submit([this, index]()
		{
			ResourceManager::Instance->MapBufferData(MaterialBindGroup.Get(), index);
		});
	}

	void Material::Destroy()
	{
		ShaderAsset.Release();
		DrawBindGroup.Release();
		MaterialBindGroup.Release();
	}
}
