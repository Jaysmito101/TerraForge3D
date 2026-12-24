#pragma once

#include "Base/Shader.h"
#include "Generators/Filters/BiomeFilter.h"
#include "Generators/Filters/Solver/SolverTexturePool.h"

#include <nlohmann/json.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

TF3D_FWD_DEC_CLASS(ApplicationState, tf3d::data)

namespace tf3d::generators
{

    struct SolverField {
        GLenum format       = GL_NONE;
        bool doubleBuffered = false;
        std::array<SolverTexturePool::Lease, 2> textures;
    };

    struct SolverPass {
        enum class Dispatch {
            Grid,
            Lines,
        };

        base::ComputeShader *shader = nullptr;
        nlohmann::json uniforms;
        std::vector<size_t> reads;
        std::vector<size_t> writes;
        std::vector<size_t> updates;
        Dispatch dispatch                = Dispatch::Grid;
        std::array<int32_t, 2> groupSize = {1, 1};
        int32_t every                    = 1;
        int32_t cost                     = 1;
        int32_t repeats                  = 1;
        int32_t firstRepeats             = 1;
        int32_t firstStride              = 1;
        bool rebindUniforms              = false;
        bool hasRun                      = false;
    };

    struct SolverOperator {
        int32_t interval = 0;
        std::vector<SolverPass> passes;
    };

    struct SolverPlan {
        static constexpr size_t BedField = 0;

        std::vector<SolverField> fields;
        std::vector<SolverOperator> operators;
        std::vector<SolverPass> setup;
        std::vector<SolverPass> steps;
        std::vector<SolverPass> finish;
    };

    class SolverShaderCache
    {
    public:
        base::ComputeShader *Load(data::ApplicationState *appState, const std::string &path);

    private:
        std::unordered_map<std::string, base::ComputeShader> m_Shaders;
    };

    std::optional<SolverPlan> BuildSolverPlan(data::ApplicationState *appState,
                                              SolverShaderCache &shaders,
                                              const BiomeFilter &filter,
                                              const BiomeFilter::State &state,
                                              int32_t resolution);

} // namespace tf3d::generators
