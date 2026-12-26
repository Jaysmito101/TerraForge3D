#pragma once

#include "Base/Base.h"
#include "Inspector/CustomInspector.h"
#include "Generators/Filters/BiomeFilterTypes.h"
#include "Generators/Filters/Execution/FilterProgram.h"

#include <nlohmann/json.hpp>

#include <memory>
#include <string>

namespace tf3d::generators
{

    struct BiomeFilterStatisticsRequirements {
        bool needsMinMax    = false;
        bool needsHistogram = false;
        std::string requestedPercentileParameter;
    };

    struct BiomeFilterRuntimeConfig {
        BiomeFilterMergeMode defaultMergeMode = BiomeFilterMergeMode::Blend;
        BiomeFilterStatisticsRequirements statistics;
        FilterProgram program;
    };

    class BiomeFilterDefinition
    {
    public:
        static std::shared_ptr<BiomeFilterDefinition> LoadFromConfig(const nlohmann::json &config);

        bool BuildInspector(inspector::CustomInspector &inspector) const;
        nlohmann::json BuildParameterSchema() const;

        inline const BiomeFilterRuntimeConfig &GetRuntime() const
        {
            return m_Runtime;
        }

        inline bool NeedsFieldStatistics() const
        {
            return m_Runtime.statistics.needsMinMax || m_Runtime.statistics.needsHistogram;
        }

        inline bool NeedsHistogram() const
        {
            return m_Runtime.statistics.needsHistogram;
        }

        inline const std::string &GetRequestedPercentileParameter() const
        {
            return m_Runtime.statistics.requestedPercentileParameter;
        }

        inline const std::string &GetGuide() const
        {
            return m_Runtime.program.guide;
        }

        inline const std::string &GetID() const
        {
            return m_ID;
        }
        inline const std::string &GetName() const
        {
            return m_Name;
        }
        inline const std::string &GetCategory() const
        {
            return m_Category;
        }
        inline const std::string &GetDescription() const
        {
            return m_Description;
        }
        inline const std::string &GetSearchText() const
        {
            return m_SearchText;
        }

    private:
        BiomeFilterDefinition() = default;

        std::string m_ID;
        std::string m_Name;
        std::string m_Category = "Other";
        std::string m_Description;
        std::string m_SearchText;
        BiomeFilterRuntimeConfig m_Runtime;
        nlohmann::json m_InspectorConfig = nlohmann::json::object();
    };

} // namespace tf3d::generators
