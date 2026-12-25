#pragma once

#include <nlohmann/json.hpp>

#include <string>

namespace tf3d::api
{

    bool ValidateSchema(const nlohmann::json &value, const nlohmann::json &schema, nlohmann::json &errors);
    bool ValidateWritable(const nlohmann::json &value, const nlohmann::json &schema, std::string &error);

} // namespace tf3d::api
