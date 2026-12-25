#pragma once

#include "API/ApiResult.h"
#include "API/Types.h"

#include <type_traits>

namespace tf3d::api
{

    Json SimplifyInputSchema(const Json &schema);
    Json SimplifyOutputSchema(const Json &schema);

    template <typename T>
    Json InputSchemaOf()
    {
        return SimplifyInputSchema(Json::parse(rfl::json::to_schema<T, rfl::NoExtraFields>()));
    }

    template <typename T>
    Json OutputSchemaOf()
    {
        if constexpr (std::is_same_v<T, JpegImage>) {
            return {{"type", "string"}, {"format", "binary"}};
        } else {
            return SimplifyOutputSchema(Json::parse(rfl::json::to_schema<T, rfl::NoExtraFields>()));
        }
    }

} // namespace tf3d::api
