#include "Base/Base.h"
#include "Base/Shader.h"
#include "Inspector/CustomInspector.h"
#include "Inspector/CustomInspectorSnapshot.h"
#include "Inspector/CustomInspectorUniforms.h"

#include <algorithm>
#include <stdexcept>
#include <type_traits>
#include <vector>

namespace tf3d::inspector
{

    namespace
    {
        CustomInspectorUniformParameter ReadParameter(const std::string &name,
                                                      const nlohmann::json &value,
                                                      const CustomInspector &inspector)
        {
            CustomInspectorUniformParameter parameter;
            if (value.is_string()) {
                parameter.path = value.get<std::string>();
            } else {
                if (!value.is_object()) {
                    throw std::runtime_error("expects an object for uniform '" + name + "'");
                }
                for (const auto &[key, entry] : value.items()) {
                    if (key != "Parameter" && key != "PresenceUniform" && key != "PointCountUniform") {
                        throw std::runtime_error("has unknown entry '" + key + "' in uniform '" + name + "'");
                    }
                }
                parameter.path              = value.at("Parameter").get<std::string>();
                parameter.presenceUniform   = value.value("PresenceUniform", "");
                parameter.pointCountUniform = value.value("PointCountUniform", "");
            }
            parameter.type = RequireParameter(inspector, parameter.path).GetType();
            return parameter;
        }

        CustomInspectorUniform ReadUniform(const std::string &name, const nlohmann::json &value, const CustomInspector &inspector)
        {
            if (value.is_boolean()) {
                return value.get<bool>() ? 1 : 0;
            }
            if (value.is_number_integer()) {
                return value.get<int32_t>();
            }
            if (value.is_number()) {
                return value.get<float>();
            }
            if (value.is_array()) {
                const auto items = value.get<std::vector<float>>();
                switch (items.size()) {
                    case 2:
                        return glm::vec2(items[0], items[1]);
                    case 3:
                        return glm::vec3(items[0], items[1], items[2]);
                    case 4:
                        return glm::vec4(items[0], items[1], items[2], items[3]);
                    default:
                        throw std::runtime_error("has uniform '" + name + "' with an unsupported number of components");
                }
            }
            return ReadParameter(name, value, inspector);
        }
    } // namespace

    void CustomInspector::ApplyToShader(tf3d::base::ShaderCore &shader,
                                        CustomInspectorValueType type,
                                        const CustomInspectorValue::ConstStoreView &stored,
                                        std::string_view uniformName,
                                        const CustomInspectorShaderOptions &options)
    {
        if (uniformName.empty()) {
            return;
        }

        switch (type) {
            case CustomInspectorValueType::Int:
                shader.SetUniform1i(std::string(uniformName), stored.Get<int32_t>());
                break;
            case CustomInspectorValueType::Float:
                shader.SetUniform1f(std::string(uniformName), stored.Get<float>());
                break;
            case CustomInspectorValueType::Bool:
                shader.SetUniform1i(std::string(uniformName), stored.Get<bool>() ? 1 : 0);
                break;
            case CustomInspectorValueType::Vector2:
                shader.SetUniform2f(std::string(uniformName), stored.Get<glm::vec2>());
                break;
            case CustomInspectorValueType::Vector3:
                shader.SetUniform3f(std::string(uniformName), stored.Get<glm::vec3>());
                break;
            case CustomInspectorValueType::Vector4:
                shader.SetUniform4f(std::string(uniformName), stored.Get<glm::vec4>());
                break;
            case CustomInspectorValueType::FloatArray: {
                const auto values = stored.Get<std::vector<float>>();
                if (!values.empty()) {
                    shader.SetUniform1fv(std::string(uniformName), values.data(), static_cast<int>(values.size()));
                }
                break;
            }
            case CustomInspectorValueType::Texture: {
                const auto texture    = stored.Get<std::shared_ptr<tf3d::base::Texture2D>>();
                const bool hasTexture = texture != nullptr && texture->IsLoaded();
                if (hasTexture && options.textureSlot != nullptr) {
                    shader.SetUniform1i(std::string(uniformName),
                                        texture->Bind(static_cast<uint32_t>((*options.textureSlot)++)));
                }
                if (!options.presenceUniform.empty()) {
                    shader.SetUniform1i(std::string(options.presenceUniform), hasTexture ? 1 : 0);
                }
                break;
            }
            case CustomInspectorValueType::Path: {
                const auto points    = stored.Get<std::vector<glm::vec2>>();
                const int pointCount = std::min(static_cast<int>(points.size()),
                                                static_cast<int>(CustomInspectorMaxPathPoints));
                for (int pointIndex = 0; pointIndex < pointCount; ++pointIndex) {
                    shader.SetUniform2f(std::string(uniformName) + "[" + std::to_string(pointIndex) + "]",
                                        points[static_cast<size_t>(pointIndex)]);
                }
                shader.SetUniform1i(
                    options.pointCountUniform.empty()
                        ? std::string(uniformName) + "Count"
                        : options.pointCountUniform,
                    pointCount);
                break;
            }
            case CustomInspectorValueType::Curve: {
                if (!options.bindCurve) {
                    break;
                }
                const auto points    = stored.Get<std::vector<glm::vec2>>();
                const int pointCount = std::clamp(static_cast<int>(points.size()),
                                                  2,
                                                  static_cast<int>(CustomInspectorMaxCurvePoints));
                for (int pointIndex = 0; pointIndex < static_cast<int>(CustomInspectorMaxCurvePoints); ++pointIndex) {
                    const glm::vec2 point = pointIndex < static_cast<int>(points.size())
                                                ? points[static_cast<size_t>(pointIndex)]
                                                : glm::vec2(0.0f);
                    shader.SetUniform2f(std::string(uniformName) + "[" + std::to_string(pointIndex) + "]", point);
                }
                shader.SetUniform1i(
                    options.pointCountUniform.empty()
                        ? std::string(uniformName) + "PointCount"
                        : options.pointCountUniform,
                    pointCount);
                break;
            }
            case CustomInspectorValueType::String:
            case CustomInspectorValueType::Unknown:
            case CustomInspectorValueType::Count:
            default:
                break;
        }
    }

    void CustomInspector::ApplyToShader(tf3d::base::ShaderCore &shader, std::string_view uniformPrefix) const
    {
        for (const auto &widgetLabel : m_WidgetState.order) {
            if (!IsWidgetVisible(widgetLabel)) {
                continue;
            }

            const auto widgetIterator = m_WidgetState.byName.find(widgetLabel);
            if (widgetIterator == m_WidgetState.byName.end()) {
                continue;
            }
            const auto valuePath = PathForWidget(widgetLabel);
            if (valuePath.empty()) {
                continue;
            }

            const auto valueIterator = m_ValueState.metadata.find(valuePath);
            if (valueIterator == m_ValueState.metadata.end()) {
                continue;
            }
            const auto &uniformValue      = valueIterator->second;
            const std::string uniformName = uniformValue.IsShaderUniformConfigured()
                                                ? uniformValue.GetShaderUniformName()
                                                : std::string(uniformPrefix) + uniformValue.GetName();
            CustomInspector::ApplyToShader(shader,
                                           uniformValue.GetType(),
                                           m_ValueState.dataStore.At(valuePath),
                                           uniformName);
        }
    }

    void CustomInspector::ApplyToShader(const CustomInspectorSnapshot &snapshot,
                                        tf3d::base::ShaderCore &shader,
                                        std::string_view uniformPrefix) const
    {
        for (const auto &widgetLabel : m_WidgetState.order) {
            if (!IsWidgetVisible(widgetLabel, &snapshot.GetDataStore())) {
                continue;
            }

            const auto widgetIterator = m_WidgetState.byName.find(widgetLabel);
            if (widgetIterator == m_WidgetState.byName.end()) {
                continue;
            }

            const auto valuePath = PathForWidget(widgetLabel);
            if (valuePath.empty()) {
                continue;
            }

            const auto valueIterator = m_ValueState.metadata.find(valuePath);
            if (valueIterator == m_ValueState.metadata.end()) {
                continue;
            }

            const auto &uniformValue      = valueIterator->second;
            const std::string uniformName = uniformValue.IsShaderUniformConfigured()
                                                ? uniformValue.GetShaderUniformName()
                                                : std::string(uniformPrefix) + uniformValue.GetName();
            CustomInspector::ApplyToShader(shader,
                                           uniformValue.GetType(),
                                           snapshot.GetDataStore().At(valuePath),
                                           uniformName);
        }
    }

    const CustomInspectorValue &RequireParameter(const CustomInspector &inspector, const std::string &path)
    {
        const auto *parameter = inspector.Root().Find(path);
        if (parameter == nullptr) {
            throw std::runtime_error("references unknown inspector parameter '" + path + "'");
        }
        return *parameter;
    }

    void CustomInspectorUniforms::Add(const nlohmann::json &declarations, const CustomInspector &inspector)
    {
        for (const auto &[name, value] : declarations.items()) {
            m_Uniforms[name] = ReadUniform(name, value, inspector);
        }
    }

    void CustomInspectorUniforms::ApplyToShader(base::ShaderCore &shader, const CustomInspectorDataStore &values, int firstTextureSlot) const
    {
        int textureSlot = firstTextureSlot;
        for (const auto &[name, uniform] : m_Uniforms) {
            std::visit(
                [&](const auto &value) {
                    using T = std::decay_t<decltype(value)>;
                    if constexpr (std::is_same_v<T, int32_t>) {
                        shader.SetUniform1i(name, value);
                    } else if constexpr (std::is_same_v<T, float>) {
                        shader.SetUniform1f(name, value);
                    } else if constexpr (std::is_same_v<T, glm::vec2>) {
                        shader.SetUniform2f(name, value);
                    } else if constexpr (std::is_same_v<T, glm::vec3>) {
                        shader.SetUniform3f(name, value);
                    } else if constexpr (std::is_same_v<T, glm::vec4>) {
                        shader.SetUniform4f(name, value);
                    } else {
                        static_assert(std::is_same_v<T, CustomInspectorUniformParameter>);
                        CustomInspectorShaderOptions options;
                        options.textureSlot       = &textureSlot;
                        options.bindCurve         = true;
                        options.presenceUniform   = value.presenceUniform;
                        options.pointCountUniform = value.pointCountUniform;
                        CustomInspector::ApplyToShader(shader, value.type, values.At(value.path), name, options);
                    }
                },
                uniform);
        }
    }

    bool CustomInspectorUniforms::UsesTexture() const
    {
        return std::ranges::any_of(m_Uniforms, [](const auto &entry) {
            const auto *parameter = std::get_if<CustomInspectorUniformParameter>(&entry.second);
            return parameter != nullptr && parameter->type == CustomInspectorValueType::Texture;
        });
    }

} // namespace tf3d::inspector
