#pragma once

#include "API/Api.h"

#include <optional>
#include <string>
#include <vector>

TF3D_FWD_DEC_CLASS(BiomeManager, tf3d::generators)

namespace tf3d::api::biomes::custom_base_shape
{

    struct LayerState {
        std::string Name;
        bool Enabled;
        bool Raise;
        double Strength;
        double Smoothing;
        OperationLink Mask;
    };

    struct CustomBaseShapeState {
        bool Enabled;
        bool FlattenBaseShape;
        std::vector<LayerState> Masks;
    };

    struct LayerInput {
        std::optional<ShortText<63>> Name;
        std::optional<bool> Enabled;
        std::optional<bool> Raise;
        std::optional<Range<0.0, 4.0>> Strength;
        std::optional<Range<0.0, 1.0>> Smoothing;
    };

    struct CustomBaseShapeChanges {
        std::optional<bool> Enabled;
        std::optional<bool> FlattenBaseShape;
        std::optional<List<LayerInput, 1, 32>> Masks;
    };

    struct GetInput {
        FIELD(BiomeId, "Biome to read.", Text);
    };

    struct UpdateInput {
        FIELD(BiomeId, "Biome to update.", Text);
        FIELD(State, "Settings to change. Omitted fields keep their value.", CustomBaseShapeChanges);
    };

    CustomBaseShapeState Describe(const generators::BiomeManager &biome);

    Result<CustomBaseShapeState> GetCustomBaseShape(const App &app, const GetInput &in);
    Result<CustomBaseShapeState> UpdateCustomBaseShape(const App &app, const UpdateInput &in);

    std::vector<Endpoint> GetEndpoints();

} // namespace tf3d::api::biomes::custom_base_shape
