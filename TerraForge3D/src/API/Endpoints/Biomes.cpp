#include "API/Endpoints/Biomes.h"
#include "API/Endpoints/Masks.h"
#include "Generators/BiomeManager.h"
#include "Generators/GenerationManager.h"

namespace tf3d::api::biomes
{

    ENDPOINT(List, {
        ABOUT("List stable biome IDs in generation order with enabled state and a compact "
              "summary of each biome's graph.",
              .readOnly = true);
        OUTPUT(BiomeList);
        HANDLER(ListBiomes);
    });

    ENDPOINT(Get, {
        ABOUT("Read one biome's general settings, base-shape state, base-noise state, custom "
              "base-shape state, and ordered filter stack. Use the operation links in this "
              "response to discover node parameter schemas.",
              .readOnly = true);
        INPUT(GetInput);
        OUTPUT(BiomeGraph);
        HANDLER(GetBiome);
    });

    ENDPOINT(Create, {
        ABOUT("Append a biome to the generation graph. The generated BiomeId is stable for "
              "the lifetime of this biome.");
        INPUT(CreateInput);
        OUTPUT(CreatedBiome);
        HANDLER(CreateBiome);
    });

    ENDPOINT(Update, {
        ABOUT("Partially update a biome's name, enabled state, or display color. Enabling or "
              "disabling the biome marks biome generation dirty; name and color edits update "
              "presentation state.");
        INPUT(UpdateInput);
        OUTPUT(BiomeState);
        HANDLER(UpdateBiome);
    });

    ENDPOINT(Move, {
        ABOUT("Move a biome to a zero-based position in the generation order. This marks both "
              "biome and mixer scopes dirty because order can affect the mixed output.");
        INPUT(MoveInput);
        OUTPUT(BiomeList);
        HANDLER(MoveBiome);
    });

    ENDPOINT(Remove, {
        ABOUT("Remove a biome by stable ID. The final remaining biome is required, so removal "
              "is rejected when the directory contains one biome.",
              .destructive = true);
        INPUT(RemoveInput);
        OUTPUT(BiomeList);
        HANDLER(RemoveBiome);
    });

    std::vector<Endpoint> GetEndpoints()
    {
        return Endpoints<List, Get, Create, Update, Move, Remove>();
    }

    using generators::BiomeManager;
    using generators::GenerationManager;

    static BiomeInfo Describe(BiomeManager &biome, int32_t order)
    {
        const auto baseShape   = biome.SaveBaseShapeSettings();
        const auto baseNoise   = biome.SaveBaseNoiseSettings();
        const auto customShape = biome.SaveCustomBaseShapeSettings();
        const bool usesDem     = baseShape->Get<std::string>("Mode", "algorithm") == "dem";
        return {
            biome.GetBiomeID().GetValue(),
            order,
            biome.GetBiomeName(),
            biome.IsEnabled(),
            {biome.GetFiltersCount(),
             usesDem ? base_shape::ShapeMode::dem : base_shape::ShapeMode::algorithm,
             baseShape->Get<std::string>("AlgorithmID", ""),
             baseNoise->Get<bool>("Enabled", false),
             customShape->Get<bool>("Enabled", false)}};
    }

    static BiomeList Describe(const GenerationManager &generation)
    {
        const auto &biomes = generation.GetBiomes();
        BiomeList list{{}, static_cast<int32_t>(biomes.size())};
        for (std::size_t index = 0; index < biomes.size(); ++index) {
            if (biomes[index] != nullptr) {
                list.items.push_back(Describe(*biomes[index], static_cast<int32_t>(index)));
            }
        }
        return list;
    }

    ApiFailure BiomeNotFound(std::string_view id)
    {
        return NotFound(errors::BiomeNotFound, "Biome", id);
    }

    Result<BiomeList> ListBiomes(const App &app, const NoInput &)
    {
        return Describe(app.generation);
    }

    static BiomeState DescribeSettings(const BiomeManager &biome)
    {
        return FromJson<BiomeState>(biome.SaveGeneralSettings()->ToJson());
    }

    Result<BiomeGraph> GetBiome(const App &app, const GetInput &in)
    {
        const std::string &id = in.BiomeId->value();
        const auto &biomes    = app.generation.GetBiomes();
        for (std::size_t index = 0; index < biomes.size(); ++index) {
            BiomeManager &biome = *biomes[index];
            if (biome.GetBiomeID().GetValue() == id) {
                return BiomeGraph{id,
                                  static_cast<int32_t>(index),
                                  DescribeSettings(biome),
                                  base_shape::Describe(biome),
                                  base_noise::Describe(biome),
                                  custom_base_shape::Describe(biome),
                                  LinkTo<masks::Get>({{"BiomeId", id}, {"MaskKind", "biome"}}),
                                  filters::Describe(biome).items};
            }
        }
        return BiomeNotFound(id);
    }

    Result<CreatedBiome> CreateBiome(const App &app, const CreateInput &in)
    {
        std::string id;
        std::string error;
        if (!app.generation.CreateBiome(in.Name->value(), id, error)) {
            return Rejected(error);
        }
        return CreatedBiome{id, Describe(app.generation)};
    }

    Result<BiomeState> UpdateBiome(const App &app, const UpdateInput &in)
    {
        BiomeManager *biome = app.generation.FindBiome(in.BiomeId->value());
        if (biome == nullptr) {
            return BiomeNotFound(in.BiomeId->value());
        }
        std::string error;
        if (!biome->LoadGeneralSettings(ToNode(in.State.value()), error)) {
            return Rejected(error);
        }
        return DescribeSettings(*biome);
    }

    Result<BiomeList> MoveBiome(const App &app, const MoveInput &in)
    {
        if (app.generation.FindBiome(in.BiomeId->value()) == nullptr) {
            return BiomeNotFound(in.BiomeId->value());
        }
        std::string error;
        if (!app.generation.MoveBiome(in.BiomeId->value(), in.TargetIndex->value(), error)) {
            return Rejected(error);
        }
        return Describe(app.generation);
    }

    Result<BiomeList> RemoveBiome(const App &app, const RemoveInput &in)
    {
        if (app.generation.FindBiome(in.BiomeId->value()) == nullptr) {
            return BiomeNotFound(in.BiomeId->value());
        }
        std::string error;
        if (!app.generation.RemoveBiome(in.BiomeId->value(), error)) {
            return Rejected(error);
        }
        return Describe(app.generation);
    }

} // namespace tf3d::api::biomes
