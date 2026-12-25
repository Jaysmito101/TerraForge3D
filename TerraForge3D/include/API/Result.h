#pragma once

#include "API/ApiResult.h"
#include "API/Types.h"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace tf3d::api
{

    inline ApiFailure Rejected(std::string reason, Json details = Json::object())
    {
        return {errors::InvalidArguments, std::move(reason), std::move(details)};
    }

    inline ApiFailure Broken(std::string reason)
    {
        return {errors::TaskException, std::move(reason)};
    }

    inline ApiFailure NotFound(const ApiError &error, std::string_view kind, std::string_view id)
    {
        return {error, std::string(kind) + " '" + std::string(id) + "' does not exist."};
    }

    std::optional<ApiFailure> CheckSettings(const Json &settings, const Json &schema, std::string message);

    Result<Json> ApplySettings(const Json &changes,
                               const std::function<exporters::SerializerNode()> &save,
                               const std::function<bool(const exporters::SerializerNode &)> &load);

} // namespace tf3d::api
