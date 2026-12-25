#include "API/Endpoints/FilterCatalog.h"
#include "Generators/BiomeManager.h"
#include "Generators/Filters/BiomeFilterDefinition.h"
#include "Generators/GenerationManager.h"

#include <algorithm>
#include <cctype>

namespace tf3d::api::filter_catalog
{

    ENDPOINT(List, {
        ABOUT("Search the compact filter catalog by ID, name, category, or description. Each "
              "result includes a schema operation reference so clients can inspect one filter at "
              "a time.",
              .readOnly = true);
        INPUT(ListInput);
        OUTPUT(FilterCatalog);
        HANDLER(ListFilters);
    });

    ENDPOINT(GetSchema, {
        ABOUT("Return one filter definition's parameter schema, including inspector types, ranges, "
              "dropdown values, labels, and descriptions.",
              .readOnly = true);
        INPUT(GetSchemaInput);
        OUTPUT(FilterSchema);
        HANDLER(GetFilterSchema);
    });

    std::vector<Endpoint> GetEndpoints()
    {
        return Endpoints<List, GetSchema>();
    }

    static std::string Lower(std::string text)
    {
        std::transform(text.begin(), text.end(), text.begin(), [](unsigned char character) {
            return static_cast<char>(std::tolower(character));
        });
        return text;
    }

    OperationLink SchemaLink(const std::string &definitionId)
    {
        return LinkTo<GetSchema>({{"FilterDefinitionId", definitionId}});
    }

    Result<FilterCatalog> ListFilters(const App &app, const ListInput &in)
    {
        const auto &search = in.Search.value();
        const auto &limit  = in.Limit.value();

        FilterCatalog catalog{{}, limit ? limit->value() : 32, search ? Lower(search->value()) : ""};
        for (const auto &filter : app.generation.GetBiomes().front()->GetFilterDefinitions()) {
            if (static_cast<int32_t>(catalog.items.size()) == catalog.limit) {
                break;
            }
            if (Lower(filter->GetSearchText()).find(catalog.search) != std::string::npos) {
                catalog.items.push_back({filter->GetID(),
                                         filter->GetName(),
                                         filter->GetCategory(),
                                         filter->GetDescription(),
                                         SchemaLink(filter->GetID())});
            }
        }
        return catalog;
    }

    Result<FilterSchema> GetFilterSchema(const App &app, const GetSchemaInput &in)
    {
        const std::string &id = in.FilterDefinitionId->value();
        for (const auto &filter : app.generation.GetBiomes().front()->GetFilterDefinitions()) {
            if (filter->GetID() == id) {
                return FilterSchema{id,
                                    filter->GetName(),
                                    filter->GetCategory(),
                                    filter->GetDescription(),
                                    filter->BuildParameterSchema()};
            }
        }
        return NotFound(errors::FilterDefinitionNotFound, "Filter definition", id);
    }

} // namespace tf3d::api::filter_catalog
