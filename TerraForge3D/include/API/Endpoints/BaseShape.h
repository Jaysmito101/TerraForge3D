#pragma once

#include "API/Api.h"
#include "API/Endpoints/BaseShapeAlgorithms.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace tf3d::api::biomes::base_shape
{

    enum class ShapeMode {
        algorithm,
        dem
    };

    struct MapPosition {
        double X;
        double Y;
    };

    struct DemState {
        MapPosition MapCenter;
        double ZoomOnMap;
        int32_t ZoomResolution;
        double MapStrength;
        bool AutoZoomResolution;
    };

    struct BaseShapeState {
        ShapeMode Mode;
        std::string AlgorithmID;
        std::optional<Json> AlgorithmSettings;
        std::optional<DemState> DEM;
        std::vector<base_shape_algorithms::AlgorithmInfo> Algorithms;
        OperationLink AlgorithmSchema;
    };

    struct MapCenterInput {
        Range<-4.0, 4.0> X;
        Range<-4.0, 4.0> Y;
    };

    struct DemChanges {
        std::optional<MapCenterInput> MapCenter;
        std::optional<Range<1.0, 4096.0>> ZoomOnMap;
        std::optional<Range<0, 20>> ZoomResolution;
        std::optional<Range<0.0, 100.0>> MapStrength;
        std::optional<bool> AutoZoomResolution;
    };

    struct BaseShapeChanges {
        std::optional<ShapeMode> Mode;
        std::optional<Text> AlgorithmID;
        FIELD(AlgorithmSettings,
              "Checked against the schema of the selected algorithm, which "
              "base_shape_algorithms.get_schema returns.",
              std::optional<Json>);
        std::optional<DemChanges> DEM;
    };

    struct GetInput {
        FIELD(BiomeId, "Biome to read.", Text);
    };

    struct UpdateInput {
        FIELD(BiomeId, "Biome to update.", Text);
        FIELD(State, "Settings to change. Omitted fields keep their value.", BaseShapeChanges);
    };

    BaseShapeState Describe(generators::BiomeManager &biome);

    Result<BaseShapeState> GetBaseShape(const App &app, const GetInput &in);
    Result<BaseShapeState> UpdateBaseShape(const App &app, const UpdateInput &in);

    std::vector<Endpoint> GetEndpoints();

} // namespace tf3d::api::biomes::base_shape
