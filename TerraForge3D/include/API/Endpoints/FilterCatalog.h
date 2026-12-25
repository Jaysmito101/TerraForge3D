#pragma once

#include "API/Api.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace tf3d::api::filter_catalog
{

    struct GetSchema;

    struct FilterInfo {
        std::string id;
        std::string name;
        std::string category;
        std::string description;
        OperationLink schema;
    };

    struct FilterCatalog {
        std::vector<FilterInfo> items;
        int32_t limit;
        std::string search;
    };

    struct FilterSchema {
        std::string id;
        std::string name;
        std::string category;
        std::string description;
        Json parameters;
    };

    using SearchText = rfl::Validator<std::string, rfl::Size<rfl::Maximum<128>>>;

    struct ListInput {
        FIELD(Search, "Text to find in the ID, name, category or description.", std::optional<SearchText>);
        FIELD(Limit, "Most results to return. The default is 32.", std::optional<Range<1, 100>>);
    };

    struct GetSchemaInput {
        FIELD(FilterDefinitionId, "Filter to describe. Find IDs with filter_catalog.list.", Text);
    };

    OperationLink SchemaLink(const std::string &definitionId);

    Result<FilterCatalog> ListFilters(const App &app, const ListInput &in);
    Result<FilterSchema> GetFilterSchema(const App &app, const GetSchemaInput &in);

    std::vector<Endpoint> GetEndpoints();

} // namespace tf3d::api::filter_catalog
