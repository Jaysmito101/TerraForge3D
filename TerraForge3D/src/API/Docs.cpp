#include "API/Docs.h"

#include "Data/VersionInfo.h"

#include <cctype>
#include <sstream>
#include <utility>

namespace tf3d::api
{

    namespace
    {
        enum class DirectoryKind {
            Operations,
            Skills
        };

        std::string ResourceGroupPath(const OperationEntry &entry)
        {
            const std::size_t separator = entry.resourcePath.rfind('/');
            if (separator == std::string::npos) {
                return {};
            }
            return entry.resourcePath.substr(0, separator);
        }

        std::string OpenApiOperationSchemaReference(const OperationEntry &entry)
        {
            return "operations/" + entry.resourcePath + "/schema";
        }

        std::string OpenApiOperationResponseSchemaReference(const OperationEntry &entry)
        {
            return "operations/" + entry.resourcePath + "/response-schema";
        }

        nlohmann::json BuildDirectoryDocument(
            const std::vector<OperationEntry> &entries,
            std::string_view groupPath,
            std::string_view directoryPath,
            DirectoryKind kind)
        {
            const bool skillDirectory     = kind == DirectoryKind::Skills;
            const std::string childPrefix = groupPath.empty() ? std::string{} : std::string(groupPath) + "/";
            std::set<std::string> childGroups;
            nlohmann::json operations = nlohmann::json::array();

            for (const OperationEntry &entry : entries) {
                const std::string parentGroup = ResourceGroupPath(entry);
                if (parentGroup == groupPath) {
                    const std::string action = entry.resourcePath.substr(
                        groupPath.empty() ? 0 : groupPath.size() + 1);
                    nlohmann::json summary = {
                        {"name", action},
                        {"operationId", entry.name},
                        {"title", entry.title},
                        {"description", entry.description},
                        {"method", "POST"},
                        {"path", entry.path},
                        {"readOnly", entry.readOnly},
                        {"destructive", entry.destructive},
                        {"longRunning", entry.longRunning}};
                    summary["document"]       = skillDirectory ? OperationSkillPath(entry) : OperationDocumentPath(entry);
                    summary["operation"]      = OperationDocumentPath(entry);
                    summary["schema"]         = OperationSchemaPath(entry);
                    summary["skill"]          = OperationSkillPath(entry);
                    summary["responseSchema"] = OperationResponseSchemaPath(entry);
                    operations.push_back(std::move(summary));
                    continue;
                }

                if (!childPrefix.empty() && !parentGroup.starts_with(childPrefix)) {
                    continue;
                }
                if (parentGroup == groupPath) {
                    continue;
                }

                const std::string remainder = parentGroup.substr(childPrefix.size());
                const std::size_t separator = remainder.find('/');
                const std::string child(remainder.substr(0, separator));
                if (!child.empty()) {
                    childGroups.insert(child);
                }
            }

            const std::string currentPath = groupPath.empty()
                                                ? std::string(directoryPath)
                                                : std::string(directoryPath) + "/" + std::string(groupPath);
            nlohmann::json children       = nlohmann::json::array();
            for (const std::string &child : childGroups) {
                const std::string childPath = groupPath.empty() ? child : std::string(groupPath) + "/" + child;
                children.push_back({{"name", child}, {"path", std::string(directoryPath) + "/" + childPath}});
            }

            return {{"path", currentPath}, {"children", std::move(children)}, {skillDirectory ? "skills" : "operations", std::move(operations)}};
        }

        std::string SkillName(std::string_view operationId)
        {
            std::string name;
            name.reserve(operationId.size());
            for (const unsigned char character : operationId) {
                if (std::isalnum(character) != 0) {
                    name.push_back(static_cast<char>(std::tolower(character)));
                } else if (name.empty() || name.back() != '-') {
                    name.push_back('-');
                }
            }
            while (!name.empty() && name.back() == '-') {
                name.pop_back();
            }
            return name;
        }

        nlohmann::json ProblemSchema()
        {
            nlohmann::json schema = {
                {"type", "object"},
                {"properties", nlohmann::json::object()},
                {"required", nlohmann::json::array({"type", "title", "status", "detail", "code"})}};
            schema["properties"]["type"]    = {{"type", "string"}};
            schema["properties"]["title"]   = {{"type", "string"}};
            schema["properties"]["status"]  = {{"type", "integer"}};
            schema["properties"]["detail"]  = {{"type", "string"}};
            schema["properties"]["code"]    = {{"type", "string"}};
            schema["properties"]["details"] = {{"type", "object"}};
            return schema;
        }

        void AddProblemResponse(nlohmann::json &operation, int status, std::string description)
        {
            const std::string statusKey                                                        = std::to_string(status);
            operation["responses"][statusKey]["description"]                                   = std::move(description);
            operation["responses"][statusKey]["content"]["application/problem+json"]["schema"] = {
                {"$ref", "#/components/schemas/Problem"}};
        }
    } // namespace

    std::string OperationDocumentPath(const OperationEntry &entry)
    {
        return std::string(ApiPrefix) + "/operations/" + entry.resourcePath;
    }

    std::string OperationSchemaPath(const OperationEntry &entry)
    {
        return OperationDocumentPath(entry) + "/schema";
    }

    std::string OperationResponseSchemaPath(const OperationEntry &entry)
    {
        return OperationDocumentPath(entry) + "/response-schema";
    }

    std::string OperationSkillPath(const OperationEntry &entry)
    {
        return std::string(ApiPrefix) + "/skills/" + entry.resourcePath + ".md";
    }

    std::set<std::string> GroupPaths(const std::vector<OperationEntry> &entries)
    {
        std::set<std::string> groupPaths;
        for (const OperationEntry &entry : entries) {
            std::string groupPath = ResourceGroupPath(entry);
            while (!groupPath.empty()) {
                groupPaths.insert(groupPath);
                const std::size_t separator = groupPath.rfind('/');
                if (separator == std::string::npos) {
                    break;
                }
                groupPath.resize(separator);
            }
        }
        return groupPaths;
    }

    nlohmann::json BuildOperationsDocument(const std::vector<OperationEntry> &entries, std::string_view groupPath)
    {
        return BuildDirectoryDocument(
            entries, groupPath, std::string(ApiPrefix) + "/operations", DirectoryKind::Operations);
    }

    nlohmann::json BuildSkillsDocument(const std::vector<OperationEntry> &entries, std::string_view groupPath)
    {
        return BuildDirectoryDocument(
            entries, groupPath, std::string(ApiPrefix) + "/skills", DirectoryKind::Skills);
    }

    nlohmann::json BuildOperationDocument(const OperationEntry &entry)
    {
        nlohmann::json document = {
            {"operationId", entry.name},
            {"title", entry.title},
            {"description", entry.description},
            {"method", "POST"},
            {"path", entry.path},
            {"readOnly", entry.readOnly},
            {"destructive", entry.destructive},
            {"longRunning", entry.longRunning},
            {"schema", OperationSchemaPath(entry)},
            {"skill", OperationSkillPath(entry)},
            {"responseSchema", OperationResponseSchemaPath(entry)},
            {"requestBodySchema", entry.inputSchema},
            {"source", entry.source}};
        return document;
    }

    nlohmann::json BuildOperationSchema(const OperationEntry &entry, std::string_view idReference)
    {
        nlohmann::json schema = entry.inputSchema;
        schema["$schema"]     = "https://json-schema.org/draft/2020-12/schema";
        schema["$id"]         = idReference;
        schema["title"]       = entry.title;
        schema["description"] = entry.description;
        return schema;
    }

    nlohmann::json BuildOperationResponseSchema(const OperationEntry &entry, std::string_view idReference)
    {
        nlohmann::json schema = entry.responseSchema;
        schema["$schema"]     = "https://json-schema.org/draft/2020-12/schema";
        schema["$id"]         = idReference;
        schema["title"]       = entry.title + " response";
        schema["description"] = "Response returned by " + entry.name + ".";
        return schema;
    }

    std::string BuildOperationSkill(const OperationEntry &entry)
    {
        std::ostringstream skill;
        skill << "---\n"
              << "name: " << SkillName(entry.name) << "\n"
              << "description: " << nlohmann::json(entry.description).dump() << "\n"
              << "---\n\n"
              << "# " << entry.title << "\n\n"
              << entry.description << "\n\n"
              << "Call `POST " << entry.path << "`.\n\n";

        skill << "Send the arguments as a JSON object with `Content-Type: application/json`. "
              << "Send `{}` when there are none.\n\n"
              << "Resolve route paths with the public base URL from the root API skill, preserving any proxy path prefix.\n\n"
              << "The argument schema is available at `GET " << OperationSchemaPath(entry) << "`.\n\n"
              << "```json\n"
              << entry.inputSchema.dump(2)
              << "\n```\n\n"
              << "The response schema is available at `GET " << OperationResponseSchemaPath(entry) << "`.\n\n";
        skill << "The operation details are available at `GET " << OperationDocumentPath(entry) << "`.\n";
        return skill.str();
    }

    nlohmann::json BuildOpenApiDocument(const std::vector<OperationEntry> &entries)
    {
        nlohmann::json document                      = nlohmann::json::object();
        document["openapi"]                          = "3.1.1";
        document["info"]                             = {{"title", "TerraForge3D API"}, {"version", TERR3D_VERSION_STRING}};
        document["servers"]                          = nlohmann::json::array({{{"url", "../.."}}});
        document["paths"]                            = nlohmann::json::object();
        document["components"]["schemas"]["Problem"] = ProblemSchema();
        const nlohmann::json stringSchema            = {{"type", "string"}};
        const nlohmann::json booleanSchema           = {{"type", "boolean"}};

        nlohmann::json directoryChildSchema = nlohmann::json::object();
        directoryChildSchema["type"]        = "object";
        directoryChildSchema["properties"]  = {
            {"name", stringSchema},
            {"path", stringSchema}};
        directoryChildSchema["required"] = nlohmann::json::array({"name", "path"});

        nlohmann::json summarySchema = nlohmann::json::object();
        summarySchema["type"]        = "object";
        summarySchema["properties"]  = {
            {"name", stringSchema},
            {"operationId", stringSchema},
            {"title", stringSchema},
            {"description", stringSchema},
            {"method", {{"const", "POST"}}},
            {"path", stringSchema},
            {"readOnly", booleanSchema},
            {"destructive", booleanSchema},
            {"longRunning", booleanSchema},
            {"document", stringSchema},
            {"operation", stringSchema},
            {"schema", stringSchema},
            {"responseSchema", stringSchema},
            {"skill", stringSchema}};

        nlohmann::json directorySchema = nlohmann::json::object();
        directorySchema["type"]        = "object";
        directorySchema["properties"]  = {
            {"path", stringSchema},
            {"children", {{"type", "array"}, {"items", directoryChildSchema}}},
            {"operations", {{"type", "array"}, {"items", summarySchema}}},
            {"skills", {{"type", "array"}, {"items", summarySchema}}}};
        directorySchema["required"]                             = nlohmann::json::array({"path", "children"});
        document["components"]["schemas"]["OperationDirectory"] = std::move(directorySchema);

        nlohmann::json operationDocumentSchema = nlohmann::json::object();
        operationDocumentSchema["type"]        = "object";
        operationDocumentSchema["properties"]  = {
            {"operationId", stringSchema},
            {"title", stringSchema},
            {"description", stringSchema},
            {"method", {{"const", "POST"}}},
            {"path", stringSchema},
            {"readOnly", booleanSchema},
            {"destructive", booleanSchema},
            {"longRunning", booleanSchema},
            {"schema", stringSchema},
            {"skill", stringSchema},
            {"responseSchema", stringSchema},
            {"requestBodySchema", {{"type", "object"}}},
            {"source", stringSchema}};
        operationDocumentSchema["required"]                    = nlohmann::json::array({"operationId", "title", "description", "method", "path", "source",
                                                                                        "readOnly", "destructive", "longRunning", "schema", "skill"});
        document["components"]["schemas"]["OperationDocument"] = std::move(operationDocumentSchema);

        for (const OperationEntry &entry : entries) {
            nlohmann::json operation = nlohmann::json::object();
            operation["operationId"] = entry.name;
            operation["summary"]     = entry.title;
            operation["description"] = entry.description;
            operation["tags"]        = nlohmann::json::array({entry.resourcePath.substr(0, entry.resourcePath.find('/'))});

            operation["requestBody"]["required"]                              = true;
            operation["requestBody"]["content"]["application/json"]["schema"] = entry.inputSchema;

            operation["responses"]["200"]["description"]                           = "Operation completed.";
            operation["responses"]["200"]["content"][entry.responseType]["schema"] = entry.responseSchema;
            AddProblemResponse(operation, 400, "Invalid request.");
            AddProblemResponse(operation, 404, "The requested resource was not found.");
            AddProblemResponse(operation, 500, "Operation failed.");
            AddProblemResponse(operation, 503, "The application is unavailable.");
            AddProblemResponse(operation, 504, "The operation timed out.");

            document["paths"][entry.path]["post"] = std::move(operation);

            nlohmann::json getOperationDocument = {
                {"operationId", "getOperation_" + entry.name},
                {"summary", "Get details for " + entry.title},
                {"responses", {{"200", {{"description", "Operation details."}, {"content", {{"application/json", {{"schema", {{"$ref", "#/components/schemas/OperationDocument"}}}}}}}}}}}};
            document["paths"][OperationDocumentPath(entry)]["get"] = std::move(getOperationDocument);

            nlohmann::json getSchema = {
                {"operationId", "getSchema_" + entry.name},
                {"summary", "Get the composed argument schema for " + entry.title},
                {"responses", {{"200", {{"description", "Composed JSON Schema."}, {"content", {{"application/schema+json", {{"schema", BuildOperationSchema(entry, OpenApiOperationSchemaReference(entry))}}}}}}}}}};
            document["paths"][OperationSchemaPath(entry)]["get"] = std::move(getSchema);

            nlohmann::json getResponseSchema = {
                {"operationId", "getResponseSchema_" + entry.name},
                {"summary", "Get the response schema for " + entry.title},
                {"responses", {{"200", {{"description", "Composed JSON Schema."}, {"content", {{"application/schema+json", {{"schema", BuildOperationResponseSchema(entry, OpenApiOperationResponseSchemaReference(entry))}}}}}}}}}};
            document["paths"][OperationResponseSchemaPath(entry)]["get"] = std::move(getResponseSchema);

            nlohmann::json getSkill = {
                {"operationId", "getSkill_" + entry.name},
                {"summary", "Get the generated skill for " + entry.title},
                {"responses", {{"200", {{"description", "Operation skill instructions."}, {"content", {{"text/markdown", {{"schema", {{"type", "string"}}}}}}}}}}}};
            document["paths"][OperationSkillPath(entry)]["get"] = std::move(getSkill);
        }

        const auto addDirectoryRoute = [&document](const std::string &path,
                                                   const std::string &operationId,
                                                   const std::string &summary) {
            document["paths"][path]["get"] = {
                {"operationId", operationId},
                {"summary", summary},
                {"responses", {{"200", {{"description", summary}, {"content", {{"application/json", {{"schema", {{"$ref", "#/components/schemas/OperationDirectory"}}}}}}}}}}}};
        };

        addDirectoryRoute("/api/v1/operations", "listOperationGroups", "List top-level operation groups");
        addDirectoryRoute("/api/v1/skills", "listSkillGroups", "List top-level skill groups");
        for (const std::string &groupPath : GroupPaths(entries)) {
            addDirectoryRoute("/api/v1/operations/" + groupPath,
                              "listOperations_" + groupPath,
                              "List operations in " + groupPath);
            addDirectoryRoute("/api/v1/skills/" + groupPath,
                              "listSkills_" + groupPath,
                              "List skills in " + groupPath);
        }

        const auto addJsonGet = [&document](const std::string &path,
                                            const std::string &operationId,
                                            const std::string &summary) {
            document["paths"][path]["get"] = {
                {"operationId", operationId},
                {"summary", summary},
                {"responses", {{"200", {{"description", summary}, {"content", {{"application/json", {{"schema", {{"type", "object"}}}}}}}}}}}};
        };
        addJsonGet("/api/v1/openapi.json", "getOpenApiDocument", "Get the OpenAPI document");

        document["paths"]["/api/skill.md"]["get"] = {
            {"operationId", "getApiSkill"},
            {"summary", "Get API usage instructions"},
            {"responses", {{"200", {{"description", "API usage instructions."}, {"content", {{"text/markdown", {{"schema", {{"type", "string"}}}}}}}}}}}};
        document["paths"]["/api/docs"]["get"] = {
            {"operationId", "getApiPlayground"},
            {"summary", "Open the API playground"},
            {"responses", {{"200", {{"description", "Bundled API playground page."}, {"content", {{"text/html", {{"schema", {{"type", "string"}}}}}}}}}}}};

        return document;
    }

} // namespace tf3d::api
