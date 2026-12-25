#include "API/Endpoints/CustomBaseShape.h"
#include "API/Endpoints/Biomes.h"
#include "API/Endpoints/Masks.h"
#include "Generators/BiomeManager.h"
#include "Generators/GenerationManager.h"

namespace tf3d::api::biomes::custom_base_shape
{

    ENDPOINT(Get, {
        ABOUT("Read custom base-shape enablement, flattening, and ordered mask layers. Each layer "
              "includes a reference to its mask resource and drawing operations.",
              .readOnly = true);
        INPUT(GetInput);
        OUTPUT(CustomBaseShapeState);
        HANDLER(GetCustomBaseShape);
    });

    ENDPOINT(Update, {
        ABOUT("Partially update custom base-shape enablement, flattening, or the ordered layer "
              "list. Update each layer's base mask and strokes through its mask operations.");
        INPUT(UpdateInput);
        OUTPUT(CustomBaseShapeState);
        HANDLER(UpdateCustomBaseShape);
    });

    std::vector<Endpoint> GetEndpoints()
    {
        return Endpoints<Get, Update>();
    }

    CustomBaseShapeState Describe(const generators::BiomeManager &biome)
    {
        Json state   = biome.SaveCustomBaseShapeSettings()->ToJson();
        Json &layers = state["Masks"];
        for (std::size_t index = 0; index < layers.size(); ++index) {
            layers[index]["Mask"] = ToJson(LinkTo<masks::Get>({{"BiomeId", biome.GetBiomeID().GetValue()},
                                                               {"MaskKind", "custom-base-shape"},
                                                               {"MaskIndex", index}}));
        }
        return FromJson<CustomBaseShapeState>(state);
    }

    Result<CustomBaseShapeState> GetCustomBaseShape(const App &app, const GetInput &in)
    {
        const auto *biome = app.generation.FindBiome(in.BiomeId->value());
        if (biome == nullptr) {
            return BiomeNotFound(in.BiomeId->value());
        }
        return Describe(*biome);
    }

    Result<CustomBaseShapeState> UpdateCustomBaseShape(const App &app, const UpdateInput &in)
    {
        auto *biome = app.generation.FindBiome(in.BiomeId->value());
        if (biome == nullptr) {
            return BiomeNotFound(in.BiomeId->value());
        }
        std::string error;
        if (!biome->LoadCustomBaseShapeSettings(ToNode(in.State.value()), error)) {
            return Rejected(error);
        }
        return Describe(*biome);
    }

} // namespace tf3d::api::biomes::custom_base_shape
