#pragma once

#include "Base/Base.h"

#include <string_view>

namespace tf3d::generators
{

    enum class BiomeFilterMergeMode {
        Override,
        Add,
        Subtract,
        Multiply,
        Blend,
    };

    inline constexpr BiomeFilterMergeMode BiomeFilterMergeModeFromString(std::string_view value) noexcept
    {
        if (value == "Override") {
            return BiomeFilterMergeMode::Override;
        }
        if (value == "Add") {
            return BiomeFilterMergeMode::Add;
        }
        if (value == "Subtract") {
            return BiomeFilterMergeMode::Subtract;
        }
        if (value == "Multiply") {
            return BiomeFilterMergeMode::Multiply;
        }
        return BiomeFilterMergeMode::Blend;
    }

} // namespace tf3d::generators
