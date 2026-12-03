#pragma once

#include "SlangReflection.h"
#include "YamlUtilities.h"

#include <glm/glm.hpp>
#include <yaml-cpp/yaml.h>
#include <imgui.h>

#include <cstdint>
#include <string>

namespace HBL2
{
    namespace ShaderReflect
    {
        StaticDArray<Handle<BindGroup>, 4> GetBindGroupsFromYAML(const ShaderReflectionData& reflectionData, const YAML::Node& properties, Span<const uint32_t> sets);
    }
}