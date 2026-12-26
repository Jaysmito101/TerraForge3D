#pragma once

#include "API/Api.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

TF3D_FWD_DEC_CLASS(BiomeManager, tf3d::generators)

namespace tf3d::api::biomes::filters
{

    enum class Merge {
        override,
        add,
        subtract,
        multiply,
        blend
    };

    struct FilterState {
        std::string ID;
        std::string DefinitionID;
        std::string Name;
        std::string Category;
        int32_t Position;
        bool Enabled;
        bool UseMask;
        bool InvertMask;
        double Strength;
        Merge MergeMode;
        Json Parameters;
        OperationLink Mask;
        std::optional<bool> UseGuide;
        std::optional<bool> InvertGuide;
        std::optional<OperationLink> Guide;
        OperationLink Schema;
    };

    struct FilterStack {
        std::vector<FilterState> items;
        int32_t count;
    };

    struct FilterChanges {
        std::optional<bool> Enabled;
        std::optional<bool> UseMask;
        std::optional<bool> InvertMask;
        std::optional<bool> UseGuide;
        std::optional<bool> InvertGuide;
        std::optional<Range<0.0, 1.0>> Strength;
        std::optional<Merge> MergeMode;
        FIELD(Parameters,
              "Checked against this filter's own schema, which filter_catalog.get_schema returns "
              "for its DefinitionID.",
              std::optional<Json>);
    };

    struct GetStackInput {
        FIELD(BiomeId, "Biome that owns the filters.", Text);
    };

    struct AddInput {
        FIELD(BiomeId, "Biome to add the filter to.", Text);
        FIELD(FilterDefinitionId, "Filter to add. Find IDs with filter_catalog.list.", Text);
        FIELD(Position, "Where to insert it, starting at 0. The default is the end.", std::optional<Range<0, 256>>);
    };

    struct GetInput {
        FIELD(BiomeId, "Biome that owns the filter.", Text);
        FIELD(FilterId, "Filter to read.", Text);
    };

    struct UpdateInput {
        FIELD(BiomeId, "Biome that owns the filter.", Text);
        FIELD(FilterId, "Filter to update.", Text);
        FIELD(State, "Settings to change. Omitted fields keep their value.", FilterChanges);
    };

    struct MoveInput {
        FIELD(BiomeId, "Biome that owns the filter.", Text);
        FIELD(FilterId, "Filter to move.", Text);
        FIELD(TargetIndex, "New position, starting at 0.", Range<0, 256>);
    };

    struct RemoveInput {
        FIELD(BiomeId, "Biome that owns the filter.", Text);
        FIELD(FilterId, "Filter to remove.", Text);
    };

    FilterStack Describe(const generators::BiomeManager &biome);
    ApiFailure FilterNotFound(std::string_view id);

    Result<FilterStack> GetFilterStack(const App &app, const GetStackInput &in);
    Result<FilterState> AddFilter(const App &app, const AddInput &in);
    Result<FilterState> GetFilter(const App &app, const GetInput &in);
    Result<FilterState> UpdateFilter(const App &app, const UpdateInput &in);
    Result<FilterState> MoveFilter(const App &app, const MoveInput &in);
    Result<FilterStack> RemoveFilter(const App &app, const RemoveInput &in);

    std::vector<Endpoint> GetEndpoints();

} // namespace tf3d::api::biomes::filters
