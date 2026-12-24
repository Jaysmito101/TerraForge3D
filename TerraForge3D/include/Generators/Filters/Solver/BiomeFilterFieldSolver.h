#pragma once

#include "Generators/Filters/BiomeFilter.h"
#include "Generators/Filters/Solver/DrainageSolver.h"
#include "Generators/Filters/Solver/SolverDispatchQueue.h"
#include "Generators/Filters/Solver/SolverTexturePool.h"
#include "Generators/GenerationContext.h"
#include "Generators/GeneratorDataStatistics.h"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <functional>

TF3D_FWD_DEC_CLASS(ApplicationState, tf3d::data)

namespace tf3d::generators
{
    class BiomeFilterFieldSolver
    {
    public:
        enum class Result {
            Completed,
            Cancelled,
            Failed,
        };

        using UniformBinder = std::function<void(base::ComputeShader *, const nlohmann::json &)>;

        struct Request {
            const BiomeFilter &filter;
            const BiomeFilter::State &state;
            const GenerationContext &context;
            GeneratorDataStatistics *statistics;
            int32_t statisticsBinding;
            GeneratorData *input;
            GeneratorData *output;
            UniformBinder bindUniforms;
        };

        explicit BiomeFilterFieldSolver(data::ApplicationState *appState);

        Result Run(const Request &request);
        void ReleaseUnusedStorage();

    private:
        data::ApplicationState *m_AppState = nullptr;
        SolverTexturePool m_Pool;
        DrainageSolver m_Drainage;
    };

} // namespace tf3d::generators
