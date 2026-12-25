#pragma once

#include "API/Api.h"

#include <optional>
#include <vector>

TF3D_FWD_DEC_CLASS(BiomeManager, tf3d::generators)

namespace tf3d::api::biomes::base_noise
{

    struct BaseNoiseState {
        bool Enabled;
        bool UseMask;
        bool InvertMask;
        Json Inspector;
        OperationLink Mask;
    };

    struct BaseNoiseChanges {
        std::optional<bool> Enabled;
        std::optional<bool> UseMask;
        std::optional<bool> InvertMask;
        std::optional<Json> Inspector;
    };

    struct GetInput {
        FIELD(BiomeId, "Biome to read.", Text);
    };

    struct UpdateInput {
        FIELD(BiomeId, "Biome to update.", Text);
        FIELD(State, "Settings to change. Omitted fields keep their value.", BaseNoiseChanges);
    };

    Json StateSchema(const App &app);
    Json UpdateSchema(const App &app);

    BaseNoiseState Describe(generators::BiomeManager &biome);

    Result<BaseNoiseState> GetBaseNoise(const App &app, const GetInput &in);
    Result<BaseNoiseState> UpdateBaseNoise(const App &app, const UpdateInput &in);

    std::vector<Endpoint> GetEndpoints();

} // namespace tf3d::api::biomes::base_noise
