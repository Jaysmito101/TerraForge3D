#include "Generators/Filters/Execution/FilterDispatchQueue.h"

namespace tf3d::generators
{

    bool FilterDispatchQueue::Dispatch(base::ComputeShader &shader, int32_t groupsX, int32_t groupsY, int64_t texels)
    {
        shader.Dispatch(groupsX, groupsY, 1);
        glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT | GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);

        m_PendingTexels += texels;
        if (m_PendingTexels < TexelsPerBatch) {
            return true;
        }

        m_PendingTexels = 0;
        m_Batches.emplace_back();
        if (m_Batches.size() > MaxBatches) {
            m_Batches.front().ClientWait(GL_SYNC_FLUSH_COMMANDS_BIT, GL_TIMEOUT_IGNORED);
            m_Batches.pop_front();
        }
        return m_Context.IsCurrent();
    }

} // namespace tf3d::generators
