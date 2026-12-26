#pragma once

#include "Base/Base.h"
#include "Inspector/CustomInspector.h"

#include <glad/gl.h>
#include <nlohmann/json.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <variant>
#include <vector>

namespace tf3d::generators
{

    inline constexpr size_t MaxFilterReads = 4;

    enum class FilterFieldId : size_t {
        Input,
        Output,
        Guide,
        FirstDeclared,
    };

    struct FilterParameter {
        std::string name;
    };

    using FilterNumber = std::variant<int32_t, FilterParameter>;

    struct FilterPass {
        enum class Dispatch {
            Grid,
            Lines,
        };

        std::string shader;
        inspector::CustomInspectorUniforms uniforms;
        std::vector<FilterFieldId> reads;
        std::vector<FilterFieldId> writes;
        std::vector<FilterFieldId> updates;
        Dispatch dispatch   = Dispatch::Grid;
        FilterNumber cost   = 1;
        bool rebindUniforms = false;
    };

    struct FilterRepeatCount {
        FilterNumber first       = 1;
        FilterNumber later       = 1;
        float stepsPerCountAt512 = 0.0f;
    };

    struct FilterRepeatHalving {
        FilterNumber divisor = 1;
    };

    struct FilterStep;

    struct FilterLoop {
        size_t index = 0;
        std::variant<FilterRepeatCount, FilterRepeatHalving> repeat;
        std::vector<FilterStep> steps;
    };

    struct FilterSchedule {
        enum class Turn {
            First,
            Last,
        };

        FilterNumber interval = 1;
        Turn turn             = Turn::First;
    };

    struct FilterStep {
        FilterSchedule schedule;
        std::variant<FilterPass, FilterLoop> action;
    };

    struct FilterProgram {
        FilterNumber resolution = 0;
        std::vector<GLenum> fieldFormats;
        std::vector<FilterStep> steps;
        size_t loopCount = 0;
        std::string guide;
    };

    // Throws std::runtime_error with the reason when the configuration is invalid.
    FilterProgram BuildFilterProgram(const nlohmann::json &runtime, const inspector::CustomInspector &inspector);

} // namespace tf3d::generators
