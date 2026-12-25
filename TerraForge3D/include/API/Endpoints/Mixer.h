#pragma once

#include "API/Api.h"

#include <optional>
#include <string>
#include <vector>

namespace tf3d::api::mixer
{

    enum class MixerMethod {
        simple
    };

    struct MethodInfo {
        std::string id;
        std::string name;
        bool available;
        std::optional<std::string> reason;
    };

    struct MixerBiome {
        std::string BiomeID;
        bool Enabled;
        double Strength;
        bool UseBiomeMask;
    };

    struct SimpleMixer {
        std::vector<MixerBiome> Biomes;
    };

    struct MixerState {
        std::string Method;
        SimpleMixer Simple;
        std::vector<MethodInfo> Methods;
    };

    struct MixerBiomeInput {
        Text BiomeID;
        bool Enabled;
        Range<0.0, 1.0> Strength;
        bool UseBiomeMask;
    };

    struct SimpleMixerInput {
        List<MixerBiomeInput, 1, 64> Biomes;
    };

    struct MixerChanges {
        std::optional<MixerMethod> Method;
        std::optional<SimpleMixerInput> Simple;
    };

    struct UpdateInput {
        FIELD(State, "Settings to change. Omitted fields keep their value.", MixerChanges);
    };

    Result<MixerState> GetMixer(const App &app, const NoInput &);
    Result<MixerState> UpdateMixer(const App &app, const UpdateInput &in);

    std::vector<Endpoint> GetEndpoints();

} // namespace tf3d::api::mixer
