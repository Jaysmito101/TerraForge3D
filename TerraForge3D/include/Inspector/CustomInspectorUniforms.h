#pragma once

#include "Base/Base.h"
#include "Inspector/CustomInspectorTypes.h"

#include <cstdint>
#include <map>
#include <nlohmann/json.hpp>
#include <string>
#include <variant>

TF3D_FWD_DEC_CLASS(ShaderCore, tf3d::base)

namespace tf3d::inspector
{

    class CustomInspector;
    class CustomInspectorDataStore;
    class CustomInspectorValue;

    struct CustomInspectorUniformParameter {
        std::string path;
        CustomInspectorValueType type = CustomInspectorValueType::Unknown;
        std::string presenceUniform;
        std::string pointCountUniform;

        bool operator==(const CustomInspectorUniformParameter &) const = default;
    };

    using CustomInspectorUniform = std::variant<int32_t, float, glm::vec2, glm::vec3, glm::vec4, CustomInspectorUniformParameter>;

    class CustomInspectorUniforms
    {
    public:
        void Add(const nlohmann::json &declarations, const CustomInspector &inspector);
        void ApplyToShader(base::ShaderCore &shader, const CustomInspectorDataStore &values, int firstTextureSlot) const;
        bool UsesTexture() const;

        bool operator==(const CustomInspectorUniforms &) const = default;

    private:
        std::map<std::string, CustomInspectorUniform> m_Uniforms;
    };

    // Throws std::runtime_error when the inspector has no parameter at this path.
    const CustomInspectorValue &RequireParameter(const CustomInspector &inspector, const std::string &path);

} // namespace tf3d::inspector
