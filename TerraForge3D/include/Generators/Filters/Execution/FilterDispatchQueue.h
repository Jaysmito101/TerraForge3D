#pragma once

#include "Base/Shader.h"
#include "Base/SyncFence.h"
#include "Generators/GenerationContext.h"

#include <cstdint>
#include <deque>

namespace tf3d::generators
{
    class FilterDispatchQueue
    {
    public:
        explicit FilterDispatchQueue(const GenerationContext &context)
            : m_Context(context)
        {
        }

        bool Dispatch(base::ComputeShader &shader, int32_t groupsX, int32_t groupsY, int64_t texels);

    private:
        static constexpr int64_t TexelsPerBatch = 48ll * 1024 * 1024;
        static constexpr size_t MaxBatches      = 2;

        const GenerationContext &m_Context;
        std::deque<base::SyncFence> m_Batches;
        int64_t m_PendingTexels = 0;
    };

} // namespace tf3d::generators
