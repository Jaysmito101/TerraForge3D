#include "API/Endpoints/BaseNoise.h"
#include "API/Endpoints/Biomes.h"
#include "API/Endpoints/Masks.h"
#include "Generators/BiomeManager.h"
#include "Generators/GenerationManager.h"

namespace tf3d::api::biomes::base_noise
{

    ENDPOINT(Get, {
        ABOUT("Read base-noise enablement, optional mask usage, inspector settings, and an "
              "operation reference to its shared mask resource. Read or edit mask settings and "
              "strokes through that reference.",
              .readOnly = true);
        INPUT(GetInput);
        OUTPUT(BaseNoiseState, StateSchema);
        HANDLER(GetBaseNoise);
    });

    ENDPOINT(Update, {
        ABOUT("Partially update base-noise enablement, optional mask usage, and inspector values. "
              "Inspector values use the same generated schema and validation as the in-app "
              "inspector; mask settings and strokes have their own operations.");
        INPUT(UpdateInput, UpdateSchema);
        OUTPUT(BaseNoiseState, StateSchema);
        HANDLER(UpdateBaseNoise);
    });

    std::vector<Endpoint> GetEndpoints()
    {
        return Endpoints<Get, Update>();
    }

    Json StateSchema(const App &app)
    {
        Json schema                       = OutputSchemaOf<BaseNoiseState>();
        schema["properties"]["Inspector"] = app.generation.GetBiomes().front()->GetBaseNoiseParameterSchema();
        return schema;
    }

    Json UpdateSchema(const App &app)
    {
        Json schema                      = InputSchemaOf<UpdateInput>();
        Json &state                      = schema["properties"]["State"];
        state["properties"]["Inspector"] = app.generation.GetBiomes().front()->GetBaseNoiseParameterSchema();
        return schema;
    }

    BaseNoiseState Describe(generators::BiomeManager &biome)
    {
        Json state    = biome.SaveBaseNoiseSettings()->ToJson();
        state["Mask"] = ToJson(LinkTo<masks::Get>({{"BiomeId", biome.GetBiomeID().GetValue()},
                                                   {"MaskKind", "base-noise"}}));
        return FromJson<BaseNoiseState>(state);
    }

    Result<BaseNoiseState> GetBaseNoise(const App &app, const GetInput &in)
    {
        auto *biome = app.generation.FindBiome(in.BiomeId->value());
        if (biome == nullptr) {
            return BiomeNotFound(in.BiomeId->value());
        }
        return Describe(*biome);
    }

    Result<BaseNoiseState> UpdateBaseNoise(const App &app, const UpdateInput &in)
    {
        auto *biome = app.generation.FindBiome(in.BiomeId->value());
        if (biome == nullptr) {
            return BiomeNotFound(in.BiomeId->value());
        }
        std::string error;
        if (!biome->LoadBaseNoiseSettings(ToNode(in.State.value()), error)) {
            return Rejected(error);
        }
        return Describe(*biome);
    }

} // namespace tf3d::api::biomes::base_noise
