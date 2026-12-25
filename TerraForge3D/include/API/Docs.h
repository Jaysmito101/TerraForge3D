#pragma once

#include "API/OperationRegistry.h"

#include <nlohmann/json.hpp>

#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace tf3d::api
{

    inline constexpr std::string_view ApiPrefix = "/api/v1";

    std::string OperationDocumentPath(const OperationEntry &entry);
    std::string OperationSchemaPath(const OperationEntry &entry);
    std::string OperationResponseSchemaPath(const OperationEntry &entry);
    std::string OperationSkillPath(const OperationEntry &entry);
    std::set<std::string> GroupPaths(const std::vector<OperationEntry> &entries);

    nlohmann::json BuildOpenApiDocument(const std::vector<OperationEntry> &entries);
    nlohmann::json BuildOperationsDocument(const std::vector<OperationEntry> &entries, std::string_view groupPath);
    nlohmann::json BuildSkillsDocument(const std::vector<OperationEntry> &entries, std::string_view groupPath);
    nlohmann::json BuildOperationDocument(const OperationEntry &entry);
    nlohmann::json BuildOperationSchema(const OperationEntry &entry, std::string_view idReference);
    nlohmann::json BuildOperationResponseSchema(const OperationEntry &entry, std::string_view idReference);
    std::string BuildOperationSkill(const OperationEntry &entry);

} // namespace tf3d::api
