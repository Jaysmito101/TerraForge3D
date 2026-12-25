#include "API/Endpoints/BaseShapeAlgorithms.h"
#include "Generators/BiomeBaseShapeGenerator.h"
#include "Generators/BiomeManager.h"
#include "Generators/GenerationManager.h"

namespace tf3d::api::base_shape_algorithms
{

    ENDPOINT(List, {
        ABOUT("List all available base-shape algorithms with stable IDs and operation references "
              "for retrieving each algorithm's parameter schema.",
              .readOnly = true);
        OUTPUT(AlgorithmList);
        HANDLER(ListAlgorithms);
    });

    ENDPOINT(GetSchema, {
        ABOUT("Return one base-shape algorithm's inspector schema.",
              .readOnly = true);
        INPUT(GetSchemaInput);
        OUTPUT(AlgorithmSchema);
        HANDLER(GetAlgorithmSchema);
    });

    std::vector<Endpoint> GetEndpoints()
    {
        return Endpoints<List, GetSchema>();
    }

    OperationLink SchemaLink(const std::string &algorithmId)
    {
        return LinkTo<GetSchema>({{"AlgorithmId", algorithmId}});
    }

    std::vector<AlgorithmInfo> Describe(const generators::BiomeManager &biome)
    {
        std::vector<AlgorithmInfo> algorithms;
        for (const auto &algorithm : biome.GetBaseShapeGenerators()) {
            algorithms.push_back({algorithm->GetID(),
                                  algorithm->GetName(),
                                  algorithm->GetDescription(),
                                  SchemaLink(algorithm->GetID())});
        }
        return algorithms;
    }

    Result<AlgorithmList> ListAlgorithms(const App &app, const NoInput &)
    {
        auto algorithms  = Describe(*app.generation.GetBiomes().front());
        const auto count = static_cast<int32_t>(algorithms.size());
        return AlgorithmList{std::move(algorithms), count};
    }

    Result<AlgorithmSchema> GetAlgorithmSchema(const App &app, const GetSchemaInput &in)
    {
        const std::string &id = in.AlgorithmId->value();
        for (const auto &algorithm : app.generation.GetBiomes().front()->GetBaseShapeGenerators()) {
            if (algorithm->GetID() == id) {
                return AlgorithmSchema{id,
                                       algorithm->GetName(),
                                       algorithm->GetDescription(),
                                       algorithm->GetSettingsSchema()};
            }
        }
        return Rejected("Base-shape algorithm '" + id + "' does not exist.");
    }

} // namespace tf3d::api::base_shape_algorithms
