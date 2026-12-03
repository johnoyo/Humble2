#pragma once

#include "Base.h"
#include "BaseTypeDefinitions.h"
#include "TypeDescriptors.h"
#include "RefHandle.h"

#include "Animation/AnimationSkeleton.h"

#include <glm/glm.hpp>

#include <string>
#include <vector>
#include <filesystem>

namespace HBL2
{
	struct Vertex
	{
		glm::vec3 Position;
		glm::vec3 Normal;
		glm::vec2 UV;
		//glm::vec3 Tangent;
	};

	struct MeshExtents
	{
		glm::vec3 Min = { (std::numeric_limits<float>::max)(), (std::numeric_limits<float>::max)(), (std::numeric_limits<float>::max)() };
		glm::vec3 Max = { (std::numeric_limits<float>::min)(), (std::numeric_limits<float>::min)(), (std::numeric_limits<float>::min)() };
	};

	struct SubMesh
	{
		SubMesh() = default;
		SubMesh(const SubMeshDescriptor&& desc)
		{
			DebugName = desc.debugName;
			IndexOffset = desc.indexOffset;
			IndexCount = desc.indexCount;
			VertexOffset = desc.vertexOffset;
			VertexCount = desc.vertexCount;
			Extents = { desc.minVertex, desc.maxVertex };

			EmbededMaterial = desc.embededMaterial;
		}

		const char* DebugName = "";
		uint32_t IndexOffset = 0;
		uint32_t IndexCount = 0;
		uint32_t VertexOffset = 0;
		uint32_t VertexCount = 0;
		uint32_t InstanceOffset = 0;
		uint32_t InstanceCount = 1;
		MeshExtents Extents;

		Handle<Asset> EmbededMaterial;
	};

	struct MeshPart
	{
		MeshPart() = default;
		MeshPart(const MeshPartDescriptor&& desc)
		{
			DebugName = desc.debugName;
			IndexBuffer = desc.indexBuffer;
			VertexBuffers = desc.vertexBuffers;
			SkinBuffer = desc.skinBuffer;
			VertexCount = 0;

			for (const SubMeshDescriptor& subMeshDescriptor : desc.subMeshes)
			{
				auto& subMesh = SubMeshes.emplace_back(std::forward<const SubMeshDescriptor>(subMeshDescriptor));
				VertexCount += subMesh.VertexCount;
			}

			for (const SubMesh& subMesh : SubMeshes)
			{
				Extents.Min.x = glm::min(subMesh.Extents.Min.x, Extents.Min.x);
				Extents.Min.y = glm::min(subMesh.Extents.Min.y, Extents.Min.y);
				Extents.Min.z = glm::min(subMesh.Extents.Min.z, Extents.Min.z);

				Extents.Max.x = glm::max(subMesh.Extents.Max.x, Extents.Max.x);
				Extents.Max.y = glm::max(subMesh.Extents.Max.y, Extents.Max.y);
				Extents.Max.z = glm::max(subMesh.Extents.Max.z, Extents.Max.z);
			}

			ImportedLocalTransform = std::move(*((LocalTransform*)&desc.importedLocalTransform));
		}

		bool IsEmpty() const
		{
			return SubMeshes.empty();
		}

		bool IsSkinned() const
		{
			return SkinBuffer.IsValid();
		}

		const char* DebugName = "";
		std::vector<SubMesh> SubMeshes;
		Handle<Buffer> IndexBuffer;
		std::vector<Handle<Buffer>> VertexBuffers;
		Handle<Buffer> SkinBuffer;
		uint32_t VertexCount = 0;

		MeshExtents Extents;

		struct LocalTransform
		{
			glm::vec3 translation;
			glm::vec3 rotation;
			glm::vec3 scale;
		} ImportedLocalTransform;
	};

	struct Mesh
	{
		Mesh() = default;
		Mesh(const MeshDescriptor&& desc);
		Mesh(const MeshDescriptorEx&& desc);

		bool IsEmpty();
		void MarkAsEmpty();
		void Reimport(const MeshDescriptor&& desc);
		void Reimport(const MeshDescriptorEx&& desc);

		const char* DebugName = "";
		std::vector<MeshPart> Meshes;
		MeshExtents Extents;

		Handle<Skeleton> Skeleton;
		std::vector<Handle<AnimationClip>> AnimationClips;

	private:
		std::atomic<bool> m_HasItems{ false };
	};

	struct HBL2_API Material
	{
		Material() = default;
		Material(const MaterialDescriptor&& desc);
		Material(const MaterialDescriptorAlt&& desc);

		void Reimport(const MaterialDescriptor&& desc);
		void Reimport(const MaterialDescriptorAlt&& desc);
		void SetGlobalShaderBuffer(uint32_t index, void* userData) const;
		void SetBuffer(uint32_t index, void* userData) const;
		void Destroy();

		const char* DebugName = "";
		RefHandle<Asset> ShaderAsset;
		RefHandle<BindGroup> DrawBindGroup;
		RefHandle<BindGroup> MaterialBindGroup;

		ShaderDescriptor::RenderPipeline::PackedVariant VariantHash = {};
		bool ReceiveShadows = true;
	};
}
