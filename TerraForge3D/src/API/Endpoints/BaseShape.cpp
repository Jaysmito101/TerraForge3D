#include "API/Endpoints/BaseShape.h"
#include "API/Endpoints/Biomes.h"
#include "Generators/BiomeBaseShapeGenerator.h"
#include "Generators/BiomeManager.h"
#include "Generators/GenerationManager.h"

namespace tf3d::api::biomes::base_shape
{

    ENDPOINT(Get, {
        ABOUT("Read the selected base-shape mode and configuration. AlgorithmSettings is paired "
              "with the selected AlgorithmID, and Algorithms lists every choice with a link to "
              "its parameter schema.",
              .readOnly = true);
        INPUT(GetInput);
        OUTPUT(BaseShapeState);
        HANDLER(GetBaseShape);
    });

    ENDPOINT(Update, {
        ABOUT("Update the base-shape mode, select an algorithm by stable AlgorithmID, update that "
              "algorithm's parameters, or update DEM settings. Algorithm-specific parameters are "
              "validated against the schema for the selected algorithm. Update AlgorithmSettings "
              "and DEM separately.");
        INPUT(UpdateInput);
        OUTPUT(BaseShapeState);
        HANDLER(UpdateBaseShape);
    });

    std::vector<Endpoint> GetEndpoints()
    {
        return Endpoints<Get, Update>();
    }

    BaseShapeState Describe(generators::BiomeManager &biome)
    {
        Json state               = biome.SaveBaseShapeSettings()->ToJson();
        state["Algorithms"]      = Json::array();
        state["AlgorithmSchema"] = ToJson(base_shape_algorithms::SchemaLink(state.value("AlgorithmID", "")));

        auto result       = FromJson<BaseShapeState>(state);
        result.Algorithms = base_shape_algorithms::Describe(biome);
        return result;
    }

    static std::optional<ApiFailure> CheckAlgorithmSettings(generators::BiomeManager &biome, const Json &changes)
    {
        if (!changes.contains("AlgorithmSettings")) {
            return std::nullopt;
        }
        const std::string current = biome.SaveBaseShapeSettings()->Get<std::string>("AlgorithmID", "");
        const std::string id      = changes.value("AlgorithmID", current);
        for (const auto &algorithm : biome.GetBaseShapeGenerators()) {
            if (algorithm->GetID() == id) {
                return CheckSettings(changes.at("AlgorithmSettings"),
                                     algorithm->GetSettingsSchema(),
                                     "AlgorithmSettings do not match the selected algorithm schema.");
            }
        }
        return Rejected("AlgorithmSettings requires an available AlgorithmID.");
    }

    Result<BaseShapeState> GetBaseShape(const App &app, const GetInput &in)
    {
        auto *biome = app.generation.FindBiome(in.BiomeId->value());
        if (biome == nullptr) {
            return BiomeNotFound(in.BiomeId->value());
        }
        return Describe(*biome);
    }

    Result<BaseShapeState> UpdateBaseShape(const App &app, const UpdateInput &in)
    {
        auto *biome = app.generation.FindBiome(in.BiomeId->value());
        if (biome == nullptr) {
            return BiomeNotFound(in.BiomeId->value());
        }
        const Json changes = ToJson(in.State.value());
        if (auto failure = CheckAlgorithmSettings(*biome, changes)) {
            return *failure;
        }
        std::string error;
        if (!biome->LoadBaseShapeSettings(exporters::CreateSerializerNodeFromJson(changes), error)) {
            return Rejected(error);
        }
        return Describe(*biome);
    }

} // namespace tf3d::api::biomes::base_shape
