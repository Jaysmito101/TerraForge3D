#pragma once

#include "API/Api.h"

#include <cstdint>
#include <string>
#include <vector>

TF3D_FWD_DEC_CLASS(BiomeManager, tf3d::generators)

namespace tf3d::api::base_shape_algorithms
{

    struct GetSchema;

    struct AlgorithmInfo {
        std::string id;
        std::string name;
        std::string description;
        OperationLink schema;
    };

    struct AlgorithmList {
        std::vector<AlgorithmInfo> items;
        int32_t count;
    };

    struct AlgorithmSchema {
        std::string id;
        std::string name;
        std::string description;
        Json settings;
    };

    struct GetSchemaInput {
        FIELD(AlgorithmId, "Algorithm to describe. Find IDs with base_shape_algorithms.list.", Text);
    };

    OperationLink SchemaLink(const std::string &algorithmId);
    std::vector<AlgorithmInfo> Describe(const generators::BiomeManager &biome);

    Result<AlgorithmList> ListAlgorithms(const App &app, const NoInput &);
    Result<AlgorithmSchema> GetAlgorithmSchema(const App &app, const GetSchemaInput &in);

    std::vector<Endpoint> GetEndpoints();

} // namespace tf3d::api::base_shape_algorithms
