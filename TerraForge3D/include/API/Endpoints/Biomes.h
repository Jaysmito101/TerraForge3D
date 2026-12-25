#pragma once

#include "API/Api.h"
#include "API/Endpoints/BaseNoise.h"
#include "API/Endpoints/BaseShape.h"
#include "API/Endpoints/CustomBaseShape.h"
#include "API/Endpoints/Filters.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace tf3d::api::biomes
{

    using BiomeName = ShortText<63>;

    struct BiomeSummary {
        int32_t filterCount;
        base_shape::ShapeMode baseShapeMode;
        std::string baseShapeAlgorithmId;
        bool baseNoiseEnabled;
        bool customBaseShapeEnabled;
    };

    struct BiomeInfo {
        std::string id;
        int32_t order;
        std::string name;
        bool enabled;
        BiomeSummary summary;
    };

    struct BiomeList {
        std::vector<BiomeInfo> items;
        int32_t count;
        int32_t minimumCount = 1;
        int32_t maximumCount = 64;
    };

    struct CreatedBiome {
        std::string id;
        BiomeList directory;
    };

    struct Color {
        double X;
        double Y;
        double Z;
    };

    struct BiomeState {
        std::string Name;
        bool Enabled;
        struct Color Color;
    };

    struct BiomeGraph {
        std::string id;
        int32_t order;
        BiomeState general;
        base_shape::BaseShapeState baseShape;
        base_noise::BaseNoiseState baseNoise;
        custom_base_shape::CustomBaseShapeState customBaseShape;
        OperationLink mask;
        std::vector<biomes::filters::FilterState> filters;
    };

    struct BiomeChanges {
        std::optional<BiomeName> Name;
        std::optional<bool> Enabled;
        std::optional<struct Color> Color;
    };

    struct GetInput {
        FIELD(BiomeId, "Biome to read.", Text);
    };

    struct CreateInput {
        FIELD(Name,
              "Name shown in the editor. Must contain visible text and fit within 63 UTF-8 "
              "bytes.",
              BiomeName);
    };

    struct UpdateInput {
        FIELD(BiomeId, "Biome to update.", Text);
        FIELD(State, "Settings to change. Omitted fields keep their value.", BiomeChanges);
    };

    struct MoveInput {
        FIELD(BiomeId, "Biome to move.", Text);
        FIELD(TargetIndex, "New position, starting at 0.", Range<0, 63>);
    };

    struct RemoveInput {
        FIELD(BiomeId, "Biome to remove.", Text);
    };

    ApiFailure BiomeNotFound(std::string_view id);

    Result<BiomeList> ListBiomes(const App &app, const NoInput &);
    Result<BiomeGraph> GetBiome(const App &app, const GetInput &in);
    Result<CreatedBiome> CreateBiome(const App &app, const CreateInput &in);
    Result<BiomeState> UpdateBiome(const App &app, const UpdateInput &in);
    Result<BiomeList> MoveBiome(const App &app, const MoveInput &in);
    Result<BiomeList> RemoveBiome(const App &app, const RemoveInput &in);

    std::vector<Endpoint> GetEndpoints();

} // namespace tf3d::api::biomes
