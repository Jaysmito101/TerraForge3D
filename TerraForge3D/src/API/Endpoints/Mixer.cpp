#include "API/Endpoints/Mixer.h"
#include "Generators/GenerationManager.h"

namespace tf3d::api::mixer
{

    ENDPOINT(Get, {
        ABOUT("Read the global biome mixer method and method-specific settings. Simple is "
              "currently the only implemented mixer method.",
              .readOnly = true);
        OUTPUT(MixerState);
        HANDLER(GetMixer);
    });

    ENDPOINT(Update, {
        ABOUT("Update the global mixer method or Simple settings keyed by stable BiomeID. The full "
              "Simple.Biomes list is validated before mixer state is published. Alpha Blend is "
              "catalogued but is not yet implemented.");
        INPUT(UpdateInput);
        OUTPUT(MixerState);
        HANDLER(UpdateMixer);
    });

    std::vector<Endpoint> GetEndpoints()
    {
        return Endpoints<Get, Update>();
    }

    static MixerState Describe(const generators::GenerationManager &generation)
    {
        Json state       = generation.SaveBiomeMixerSettings()->ToJson();
        state["Methods"] = Json::array();

        auto result    = FromJson<MixerState>(state);
        result.Methods = {
            {"simple", "Simple", true, std::nullopt},
            {"alphaBlend", "Alpha Blend", false, "The Alpha Blend mixer is not implemented yet."}};
        return result;
    }

    Result<MixerState> GetMixer(const App &app, const NoInput &)
    {
        return Describe(app.generation);
    }

    Result<MixerState> UpdateMixer(const App &app, const UpdateInput &in)
    {
        std::string error;
        if (!app.generation.LoadBiomeMixerSettings(ToNode(in.State.value()), error)) {
            return Rejected(error);
        }
        return Describe(app.generation);
    }

} // namespace tf3d::api::mixer
