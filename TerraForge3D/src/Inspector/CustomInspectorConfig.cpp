#include "Base/Base.h"
#include "Data/ApplicationState.h"
#include "Inspector/CustomInspector.h"
#include "Utils/JsonIncludeResolver.h"
#include "Utils/Utils.h"

#include <filesystem>
#include <unordered_set>

namespace tf3d::inspector
{

    std::filesystem::path CustomInspector::GetConfigPath(const std::filesystem::path &dataDirectory,
                                                         std::string_view inspectorName)
    {
        if (dataDirectory.empty() || inspectorName.empty() || inspectorName == "." || inspectorName == ".." ||
            inspectorName.find_first_of("/\\") != std::string_view::npos)
            return {};

        return std::filesystem::absolute(dataDirectory) / "inspectors" / std::string(inspectorName) / "Inspector.json";
    }

    std::optional<nlohmann::json> CustomInspector::LoadConfigDocument(ApplicationState *appState,
                                                                      std::string_view inspectorName,
                                                                      std::string *error)
    {
        const auto setError = [&](std::string message) {
            if (error != nullptr) {
                *error = std::move(message);
            }
        };

        if (appState == nullptr) {
            setError("application state is null");
            return std::nullopt;
        }
        if (inspectorName.empty()) {
            setError("inspector name is empty");
            return std::nullopt;
        }

        const auto dataDirectory = std::filesystem::path(appState->constants.dataDir);
        const auto configPath    = GetConfigPath(dataDirectory, inspectorName);
        if (configPath.empty()) {
            setError("inspector name is invalid");
            return std::nullopt;
        }

        utils::JsonIncludeResolverOptions resolverOptions;
        resolverOptions.rootDirectory  = dataDirectory / "inspectors";
        resolverOptions.pathMode       = utils::JsonIncludePathMode::RelativeToIncludingFile;
        resolverOptions.restrictToRoot = true;
        const utils::JsonIncludeResolver resolver(resolverOptions);

        std::string resolveError;
        const auto config = resolver.ResolveFile(configPath, &resolveError);
        if (!config) {
            setError(std::move(resolveError));
            return std::nullopt;
        }

        if (error != nullptr) {
            error->clear();
        }
        return config;
    }

    bool CustomInspector::LoadConfig(ApplicationState *appState, std::string_view inspectorName)
    {
        std::string resolveError;
        const auto config = LoadConfigDocument(appState, inspectorName, &resolveError);
        if (!config) {
            TF3D_LOG_ERROR("Could not load inspector metadata '{}': {}", inspectorName, resolveError);
            return false;
        }
        if (!LoadConfig(*config)) {
            TF3D_LOG_ERROR("Could not load inspector metadata '{}'", inspectorName);
            return false;
        }
        return true;
    }

    bool CustomInspector::LoadConfig(const nlohmann::json &config)
    {
        Clear();
        m_ConfigState.description = config.contains("Description") && config["Description"].is_string()
                                        ? config["Description"].get<std::string>()
                                        : "";
        if (config.contains("Schema")) {
            if (!config["Schema"].is_object()) {
                TF3D_LOG_ERROR("Inspector metadata field 'Schema' must be an object");
                return false;
            }
            m_ConfigState.schemaMetadata = config["Schema"];
        }
        m_ConfigState.showResetButton = true;
        if (config.contains("ShowResetButton")) {
            if (!config["ShowResetButton"].is_boolean()) {
                TF3D_LOG_ERROR("Inspector metadata field 'ShowResetButton' must be a boolean");
                return false;
            }
            m_ConfigState.showResetButton = config["ShowResetButton"].get<bool>();
        }
        bool hasContent = false;
        try {
            const auto loadGroup = [&](const nlohmann::json &group, const std::string &sectionName) {
                if (group.contains("Params") && group["Params"].is_array()) {
                    hasContent = true;
                    for (const auto &parameter : group["Params"]) {
                        const std::string name      = parameter.value("Name", "Unnamed");
                        const std::string valueName = sectionName.empty() ? name : sectionName + "." + name;
                        auto &value                 = AddVairableFromConfig(parameter);
                        if (parameter.contains("ShaderUniform")) {
                            if (parameter["ShaderUniform"].is_string())
                                value.SetShaderUniformName(parameter["ShaderUniform"].get<std::string>());
                            else
                                TF3D_LOG_WARN("Inspector parameter '{}' has an invalid ShaderUniform; expected a string", value.GetName());
                        }
                        if (parameter.contains("Visible") && parameter["Visible"].is_boolean() && !parameter["Visible"].get<bool>())
                            continue;
                        const std::string widgetType  = parameter.value("Widget", "Input");
                        const std::string widgetLabel = parameter.value("Label", value.GetName());
                        std::string widgetKey         = widgetLabel;
                        if (m_WidgetState.byName.contains(widgetKey)) {
                            widgetKey  = sectionName.empty() ? valueName : sectionName + "/" + widgetLabel;
                            int suffix = 2;
                            while (m_WidgetState.byName.contains(widgetKey))
                                widgetKey = (sectionName.empty() ? valueName : sectionName + "/" + widgetLabel) + " " + std::to_string(suffix++);
                        }
                        auto &widget = AddWidgetFromString(widgetKey, widgetType, value.GetName());
                        widget.SetLabel(widgetLabel);
                        if (parameter.contains("Sensitivity"))
                            widget.SetSpeed(parameter["Sensitivity"].get<float>());
                        if (parameter.contains("Options")) {
                            const auto options = parameter["Options"].get<std::vector<std::string>>();
                            std::vector<int32_t> optionValues;
                            if (parameter.contains("OptionValues") && parameter["OptionValues"].is_array())
                                optionValues = parameter["OptionValues"].get<std::vector<int32_t>>();
                            widget.SetDropdownOptions(options, optionValues);
                        }
                        if (parameter.contains("Constraints")) {
                            const auto &constraints = parameter["Constraints"];
                            if (constraints.is_array() && constraints.size() >= 2) {
                                const float c0 = constraints[0].get<float>();
                                const float c1 = constraints[1].get<float>();
                                const float c2 = constraints.size() > 2 ? constraints[2].get<float>() : 0.0f;
                                const float c3 = constraints.size() > 3 ? constraints[3].get<float>() : 0.0f;
                                widget.SetConstraints(c0, c1, c2, c3);
                            }
                        }
                        if (parameter.contains("Tooltip"))
                            widget.SetTooltip(parameter["Tooltip"].get<std::string>());
                        else if (parameter.contains("Description"))
                            widget.SetTooltip(parameter["Description"].get<std::string>());
                        if (parameter.contains("Conditions") && parameter["Conditions"].is_array()) {
                            widget.ClearCondition();
                            for (const auto &condition : parameter["Conditions"]) {
                                if (!condition.is_object())
                                    continue;
                                const std::string conditionName = condition.value("Name", "");
                                if (conditionName.empty() || !condition.contains("Values") || !condition["Values"].is_array())
                                    continue;
                                widget.AddRenderOnCondition(conditionName, condition["Values"].get<std::vector<int32_t>>());
                            }
                        }
                    }
                }
                if (group.contains("Buttons") && group["Buttons"].is_array()) {
                    hasContent = true;
                    for (const auto &button : group["Buttons"]) {
                        if (!button.is_object())
                            continue;
                        const std::string action = button.value("Action", button.value("Name", "Action"));
                        const std::string label  = button.value("Label", action);
                        auto &widget             = AddWidget(label, CustomInspectorWidgetType::Button, action);
                        if (button.contains("Tooltip"))
                            widget.SetTooltip(button["Tooltip"].get<std::string>());
                        else if (button.contains("Description"))
                            widget.SetTooltip(button["Description"].get<std::string>());
                    }
                }
            };

            if (config.is_object())
                loadGroup(config, {});

            if (config.contains("Sections") && config["Sections"].is_array()) {
                for (const auto &sectionConfig : config["Sections"]) {
                    if (!sectionConfig.is_object())
                        continue;
                    const std::string name = sectionConfig.value("Name", "Section");
                    auto &section          = AddSection(
                        name,
                        sectionConfig.value("Label", name),
                        sectionConfig.value("Collapsible", false),
                        sectionConfig.value("DefaultOpen", true));
                    section.description = sectionConfig.value("Description", "");
                    if (sectionConfig.contains("CustomData"))
                        m_SectionState.customData[name] = sectionConfig["CustomData"];
                    else if (sectionConfig.contains("customData"))
                        m_SectionState.customData[name] = sectionConfig["customData"];
                    if (sectionConfig.contains("Conditions") && sectionConfig["Conditions"].is_array()) {
                        for (const auto &condition : sectionConfig["Conditions"]) {
                            if (!condition.is_object())
                                continue;
                            const std::string conditionName = condition.value("Name", "");
                            if (conditionName.empty() || !condition.contains("Values") || !condition["Values"].is_array())
                                continue;
                            section.renderConditions.push_back(
                                {conditionName, condition["Values"].get<std::vector<int32_t>>()});
                        }
                    }
                    BeginSection(name);
                    loadGroup(sectionConfig, name);
                    EndSection();
                }
            }

            ConfigureSectionSelector(config);

            if (config.contains("WidgetOrder") && config["WidgetOrder"].is_array()) {
                std::vector<std::string> orderedWidgets;
                std::unordered_set<std::string> emittedWidgets;
                const auto appendWidget = [&](const std::string &identifier) {
                    if (m_WidgetState.byName.contains(identifier) && emittedWidgets.insert(identifier).second) {
                        orderedWidgets.push_back(identifier);
                        return;
                    }
                    for (const auto &[label, widget] : m_WidgetState.byName) {
                        if (widget.m_VariableName == identifier && emittedWidgets.insert(label).second) {
                            orderedWidgets.push_back(label);
                            return;
                        }
                    }
                };
                for (const auto &identifier : config["WidgetOrder"]) {
                    if (identifier.is_string())
                        appendWidget(identifier.get<std::string>());
                }
                for (const auto &label : m_WidgetState.order) {
                    if (emittedWidgets.insert(label).second)
                        orderedWidgets.push_back(label);
                }
                m_WidgetState.order = std::move(orderedWidgets);
            }

            if (config.contains("Presets")) {
                const auto &presets = config["Presets"];
                if (!presets.is_array()) {
                    TF3D_LOG_ERROR("Inspector metadata field 'Presets' must be an array");
                    return false;
                }

                for (const auto &presetConfig : presets) {
                    if (!presetConfig.is_object()) {
                        TF3D_LOG_WARN("Skipping CustomInspector preset: expected an object");
                        continue;
                    }
                    if (!presetConfig.contains("Name") || !presetConfig["Name"].is_string()) {
                        TF3D_LOG_WARN("Skipping CustomInspector preset without a string Name");
                        continue;
                    }
                    const std::string name = presetConfig["Name"].get<std::string>();
                    if (name.empty() || name == "Default") {
                        TF3D_LOG_WARN("Skipping CustomInspector preset with reserved or empty Name '{}'", name);
                        continue;
                    }
                    if (std::any_of(m_PresetState.entries.begin(), m_PresetState.entries.end(), [&](const InspectorPreset &preset) {
                            return preset.name == name;
                        })) {
                        TF3D_LOG_WARN("Skipping duplicate CustomInspector preset '{}'", name);
                        continue;
                    }
                    if (!presetConfig.contains("Values") || !presetConfig["Values"].is_object()) {
                        TF3D_LOG_WARN("Skipping CustomInspector preset '{}': Values must be an object", name);
                        continue;
                    }

                    InspectorPreset preset;
                    preset.name        = name;
                    preset.label       = name;
                    preset.description = "Apply the " + name + " inspector preset.";
                    if (presetConfig.contains("Label")) {
                        if (!presetConfig["Label"].is_string()) {
                            TF3D_LOG_WARN("Skipping CustomInspector preset '{}': Label must be a string", name);
                            continue;
                        }
                        preset.label = presetConfig["Label"].get<std::string>();
                    }
                    if (presetConfig.contains("Description")) {
                        if (!presetConfig["Description"].is_string()) {
                            TF3D_LOG_WARN("Skipping CustomInspector preset '{}': Description must be a string", name);
                            continue;
                        }
                        preset.description = presetConfig["Description"].get<std::string>();
                    }
                    if (preset.label.empty())
                        preset.label = name;
                    preset.values = presetConfig["Values"];
                    if (!ApplyPresetValues(preset.values, preset.name, false))
                        continue;
                    m_PresetState.entries.push_back(std::move(preset));
                }
            }
        } catch (const std::exception &exception) {
            TF3D_LOG_ERROR("Failed to load inspector metadata: {}", exception.what());
            return false;
        }
        if (!hasContent)
            AddWidget("No parameters available", CustomInspectorWidgetType::Text);
        return true;
    }

} // namespace tf3d::inspector
