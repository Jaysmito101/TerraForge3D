#include "Generators/Filters/BiomeFilterDefinition.h"

#include "Utils/Utils.h"

#include <exception>

namespace tf3d::generators
{

    std::shared_ptr<BiomeFilterDefinition> BiomeFilterDefinition::LoadFromConfig(const nlohmann::json &config)
    {
        if (!config.is_object()) {
            TF3D_LOG_ERROR("Failed to load filter metadata: expected an object.");
            return nullptr;
        }

        const auto runtime   = config.value("Runtime", nlohmann::json::object());
        const auto inspector = config.value("Inspector", nlohmann::json::object());
        if (!runtime.is_object() || !inspector.is_object()) {
            TF3D_LOG_ERROR("Filter metadata must contain Runtime and Inspector objects.");
            return nullptr;
        }

        auto definition               = std::shared_ptr<BiomeFilterDefinition>(new BiomeFilterDefinition());
        definition->m_ID              = config.value("ID", "");
        definition->m_Name            = config.value("Name", definition->m_ID);
        definition->m_Category        = config.value("Category", "Other");
        definition->m_Description     = config.value("Description", "");
        definition->m_InspectorConfig = inspector;
        definition->m_SearchText      = definition->m_Category + " " + definition->m_Name + " " +
                                   definition->m_ID + " " + definition->m_Description;

        const auto defaults = runtime.value("Defaults", nlohmann::json::object());
        if (!defaults.is_object()) {
            TF3D_LOG_ERROR("Filter '{}' has an invalid Runtime.Defaults object.", definition->m_ID);
            return nullptr;
        }
        const std::string defaultMergeMode     = defaults.value("MergeMode", "Blend");
        definition->m_Runtime.defaultMergeMode = BiomeFilterMergeModeFromString(defaultMergeMode);
        if (definition->m_Runtime.defaultMergeMode == BiomeFilterMergeMode::Blend &&
            defaultMergeMode != "Blend") {
            TF3D_LOG_ERROR("Filter '{}' has an unknown default merge mode '{}'.",
                           definition->m_ID,
                           defaultMergeMode);
            return nullptr;
        }

        const auto statistics = runtime.value("Statistics", nlohmann::json::object());
        if (!statistics.is_object()) {
            TF3D_LOG_ERROR("Filter '{}' has an invalid Runtime.Statistics object.", definition->m_ID);
            return nullptr;
        }
        definition->m_Runtime.statistics.needsMinMax    = statistics.value("NeedsMinMax", false);
        definition->m_Runtime.statistics.needsHistogram = statistics.value("NeedsHistogram", false);
        definition->m_Runtime.statistics.requestedPercentileParameter =
            statistics.value("RequestedPercentileParameter", "");

        if (definition->m_ID.empty() || definition->m_Name.empty()) {
            TF3D_LOG_ERROR("Filter metadata is missing ID or Name.");
            return nullptr;
        }

        inspector::CustomInspector parameters;
        if (!definition->BuildInspector(parameters)) {
            TF3D_LOG_ERROR("Filter '{}' has an invalid Inspector.", definition->m_ID);
            return nullptr;
        }
        try {
            definition->m_Runtime.program = BuildFilterProgram(runtime, parameters);
        } catch (const std::exception &error) {
            TF3D_LOG_ERROR("Filter '{}' {}.", definition->m_ID, error.what());
            return nullptr;
        }
        return definition;
    }

    bool BiomeFilterDefinition::BuildInspector(inspector::CustomInspector &inspector) const
    {
        return inspector.LoadConfig(m_InspectorConfig);
    }

    nlohmann::json BiomeFilterDefinition::BuildParameterSchema() const
    {
        inspector::CustomInspector inspector;
        if (!BuildInspector(inspector)) {
            return nlohmann::json{{"type", "object"}, {"additionalProperties", false}};
        }
        return inspector.BuildSchema();
    }

} // namespace tf3d::generators
