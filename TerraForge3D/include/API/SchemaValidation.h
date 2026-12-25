#pragma once

#include <nlohmann/json.hpp>

namespace tf3d::api
{

    nlohmann::json CheckSchema(const nlohmann::json &value, const nlohmann::json &schema);

} // namespace tf3d::api
