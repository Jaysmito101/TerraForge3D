#pragma once

#include "Base/Shader.h"
#include "Generators/Filters/BiomeFilter.h"
#include "Generators/Filters/Execution/FilterTexturePool.h"
#include "Generators/GenerationContext.h"
#include "Generators/GeneratorDataStatistics.h"

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>

TF3D_FWD_DEC_CLASS(ApplicationState, tf3d::data)

namespace tf3d::generators
{

    struct FilterShader {
        base::ComputeShader program;
        std::array<int32_t, 2> groupSize = {1, 1};
    };

    class FilterRunner
    {
    public:
        struct Request {
            const BiomeFilter &filter;
            const BiomeFilter::State &state;
            const GenerationContext &context;
            GeneratorDataStatistics *statistics;
            GeneratorData *input;
            GeneratorData *output;
        };

        explicit FilterRunner(data::ApplicationState *appState);

        void Run(const Request &request);
        void ReleaseUnusedStorage();

    private:
        FilterShader *LoadShader(const std::string &path);
        void Merge(const Request &request, const base::Texture2DStorage &result);

        data::ApplicationState *m_AppState = nullptr;
        FilterTexturePool m_Pool;
        std::unordered_map<std::string, FilterShader> m_Shaders;
    };

} // namespace tf3d::generators
