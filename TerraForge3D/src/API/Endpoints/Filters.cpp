#include "API/Endpoints/Filters.h"
#include "API/Endpoints/Biomes.h"
#include "API/Endpoints/FilterCatalog.h"
#include "API/Endpoints/Masks.h"
#include "Generators/BiomeManager.h"
#include "Generators/Filters/BiomeFilter.h"
#include "Generators/GenerationManager.h"

namespace tf3d::api::biomes::filters
{

    ENDPOINT(GetStack, {
        ABOUT("Read filters in execution order. Use each filter's stable ID for update, move, and "
              "remove operations; use DefinitionID to resolve its parameter schema.",
              .readOnly = true);
        INPUT(GetStackInput);
        OUTPUT(FilterStack);
        HANDLER(GetFilterStack);
    });

    ENDPOINT(Add, {
        ABOUT("Add a filter definition to the end of the biome stack or insert it at Position. "
              "Resolve the filter's parameter schema from its FilterDefinitionId before setting "
              "parameters.");
        INPUT(AddInput);
        OUTPUT(FilterState);
        HANDLER(AddFilter);
    });

    ENDPOINT(Get, {
        ABOUT("Read one filter by stable FilterId, including its DefinitionID, parameters, "
              "execution position, and schema operation reference.",
              .readOnly = true);
        INPUT(GetInput);
        OUTPUT(FilterState);
        HANDLER(GetFilter);
    });

    ENDPOINT(Update, {
        ABOUT("Partially update filter behavior and parameters. Parameters are checked against "
              "this filter's own inspector schema. Its masks are separate referenced resources.");
        INPUT(UpdateInput);
        OUTPUT(FilterState);
        HANDLER(UpdateFilter);
    });

    ENDPOINT(Move, {
        ABOUT("Move a filter to a zero-based position in the biome's ordered filter stack. The "
              "filter is addressed by stable FilterId rather than its current array position.");
        INPUT(MoveInput);
        OUTPUT(FilterState);
        HANDLER(MoveFilter);
    });

    ENDPOINT(Remove, {
        ABOUT("Remove one filter by stable FilterId and return the remaining ordered filter stack.",
              .destructive = true);
        INPUT(RemoveInput);
        OUTPUT(FilterStack);
        HANDLER(RemoveFilter);
    });

    std::vector<Endpoint> GetEndpoints()
    {
        return Endpoints<GetStack, Add, Get, Update, Move, Remove>();
    }

    using generators::BiomeFilter;
    using generators::BiomeManager;

    static FilterState Describe(const BiomeManager &biome, const BiomeFilter &filter, int32_t position)
    {
        const Json saved    = filter.Save()->ToJson();
        const auto maskLink = [&](const char *kind) {
            return LinkTo<masks::Get>({{"BiomeId", biome.GetBiomeID().GetValue()},
                                       {"MaskKind", kind},
                                       {"FilterId", filter.GetID()}});
        };
        const bool hasGuide = filter.GetGuideLayer() != nullptr;
        return {filter.GetID(),
                filter.GetDefinitionID(),
                filter.GetName(),
                filter.GetCategory(),
                position,
                saved.at("Enabled"),
                saved.at("UseMask"),
                saved.at("InvertMask"),
                saved.at("Strength"),
                static_cast<Merge>(saved.at("MergeMode").get<int>()),
                saved.value("Parameters", Json::object()),
                maskLink("filter"),
                hasGuide ? std::optional<bool>(saved.at("UseGuide")) : std::nullopt,
                hasGuide ? std::optional<bool>(saved.at("InvertGuide")) : std::nullopt,
                hasGuide ? std::optional(maskLink("filter-guide")) : std::nullopt,
                filter_catalog::SchemaLink(filter.GetDefinitionID())};
    }

    FilterStack Describe(const BiomeManager &biome)
    {
        FilterStack stack{{}, biome.GetFiltersCount()};
        for (const auto &filter : biome.GetFilters()) {
            stack.items.push_back(Describe(biome, *filter, static_cast<int32_t>(stack.items.size())));
        }
        return stack;
    }

    ApiFailure FilterNotFound(std::string_view id)
    {
        return NotFound(errors::FilterNotFound, "Filter", id);
    }

    static int32_t FindPosition(const BiomeManager &biome, std::string_view filterId)
    {
        const auto &filters = biome.GetFilters();
        for (std::size_t index = 0; index < filters.size(); ++index) {
            if (filters[index]->GetID() == filterId) {
                return static_cast<int32_t>(index);
            }
        }
        return -1;
    }

    static Result<FilterState> DescribeOne(const BiomeManager &biome, const std::string &filterId)
    {
        const int32_t position = FindPosition(biome, filterId);
        if (position < 0) {
            return FilterNotFound(filterId);
        }
        return Describe(biome, *biome.GetFilters()[position], position);
    }

    Result<FilterStack> GetFilterStack(const App &app, const GetStackInput &in)
    {
        const BiomeManager *biome = app.generation.FindBiome(in.BiomeId->value());
        if (biome == nullptr) {
            return BiomeNotFound(in.BiomeId->value());
        }
        return Describe(*biome);
    }

    Result<FilterState> AddFilter(const App &app, const AddInput &in)
    {
        BiomeManager *biome = app.generation.FindBiome(in.BiomeId->value());
        if (biome == nullptr) {
            return BiomeNotFound(in.BiomeId->value());
        }
        const auto &position = in.Position.value();
        const int32_t count  = biome->GetFiltersCount();
        const int32_t target = position ? position->value() : count;
        if (target > count) {
            return Rejected("Position must be between 0 and the current filter count.");
        }
        std::string filterId;
        std::string error;
        const int index = biome->AddFilterByDefinitionID(in.FilterDefinitionId->value(), filterId, error);
        if (index < 0) {
            return Rejected(error);
        }
        if (target != index && !biome->ReorderFilter(filterId, target, error)) {
            biome->RemoveFilter(index);
            return Rejected(error);
        }
        return DescribeOne(*biome, filterId);
    }

    Result<FilterState> GetFilter(const App &app, const GetInput &in)
    {
        const BiomeManager *biome = app.generation.FindBiome(in.BiomeId->value());
        if (biome == nullptr) {
            return BiomeNotFound(in.BiomeId->value());
        }
        return DescribeOne(*biome, in.FilterId->value());
    }

    Result<FilterState> UpdateFilter(const App &app, const UpdateInput &in)
    {
        BiomeManager *biome = app.generation.FindBiome(in.BiomeId->value());
        if (biome == nullptr) {
            return BiomeNotFound(in.BiomeId->value());
        }
        const std::string &filterId = in.FilterId->value();
        const auto filter           = biome->FindFilter(filterId);
        if (filter == nullptr) {
            return FilterNotFound(filterId);
        }

        const FilterChanges &changes = in.State.value();
        if ((changes.UseGuide || changes.InvertGuide) && filter->GetGuideLayer() == nullptr) {
            return Rejected("This filter has no guide mask.");
        }
        const auto &parameters = changes.Parameters.value();
        if (parameters) {
            auto failure = CheckSettings(*parameters,
                                         filter->GetParameterSchema(),
                                         "Parameters do not match this filter's schema.");
            if (failure) {
                failure->details["schema"] = ToJson(filter_catalog::SchemaLink(filter->GetDefinitionID()));
                return *failure;
            }
        }

        const auto settings = ToNode(changes);
        if (changes.MergeMode) {
            settings->Set("MergeMode", static_cast<int32_t>(*changes.MergeMode));
        }
        std::string error;
        if (!biome->LoadFilter(filterId, settings, error)) {
            return Rejected(error);
        }
        return DescribeOne(*biome, filterId);
    }

    Result<FilterState> MoveFilter(const App &app, const MoveInput &in)
    {
        BiomeManager *biome = app.generation.FindBiome(in.BiomeId->value());
        if (biome == nullptr) {
            return BiomeNotFound(in.BiomeId->value());
        }
        const std::string &filterId = in.FilterId->value();
        if (biome->FindFilter(filterId) == nullptr) {
            return FilterNotFound(filterId);
        }
        std::string error;
        if (!biome->ReorderFilter(filterId, in.TargetIndex->value(), error)) {
            return Rejected(error);
        }
        return DescribeOne(*biome, filterId);
    }

    Result<FilterStack> RemoveFilter(const App &app, const RemoveInput &in)
    {
        BiomeManager *biome = app.generation.FindBiome(in.BiomeId->value());
        if (biome == nullptr) {
            return BiomeNotFound(in.BiomeId->value());
        }
        const int32_t position = FindPosition(*biome, in.FilterId->value());
        if (position < 0) {
            return FilterNotFound(in.FilterId->value());
        }
        if (!biome->RemoveFilter(position)) {
            return Broken("The filter could not be removed.");
        }
        return Describe(*biome);
    }

} // namespace tf3d::api::biomes::filters
