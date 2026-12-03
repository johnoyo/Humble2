#pragma once

#include "SlangReflection.h"
#include "YamlUtilities.h"
#include "JobSystem.h"
#include "Collections/StaticFunction.h"

#include <glm/glm.hpp>
#include <yaml-cpp/yaml.h>
#include <imgui.h>

#include <cstdint>
#include <string>

namespace HBL2
{
    namespace ShaderReflect
    {
        HBL2_API StaticDArray<Handle<BindGroup>, 4> GetBindGroupsFromYAML(const ShaderReflectionData& reflectionData, const YAML::Node& properties, Span<const uint32_t> sets);
        HBL2_API void PopulateBindGroupDataFromYAML(const ShaderReflectionData& reflectionData, const YAML::Node& properties, Span<const uint32_t> sets, StaticArray<std::vector<uint8_t>, 8>& uniformBufferData, StaticArray<uint32_t, 8>& uniformTextureData);
        HBL2_API void DrawBindGroupData(const ShaderReflectionData& reflectionData, Span<const uint32_t> sets, StaticArray<std::vector<uint8_t>, 8>& uniformBufferData, StaticArray<uint32_t, 8>& uniformTextureData, bool& needsReimport, bool& bindGroupNeedsReimport, JobContext& textureLoadingCtx, StaticFunction<void(uint32_t, std::vector<uint8_t>&), 128>&& onDirty);
    }
}