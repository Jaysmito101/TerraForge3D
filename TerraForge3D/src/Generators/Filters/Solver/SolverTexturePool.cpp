#include "Generators/Filters/Solver/SolverTexturePool.h"

#include <algorithm>
#include <utility>

namespace tf3d::generators
{

    void SolverTexturePool::Returner::operator()(base::Texture2DStorage *texture) const
    {
        std::unique_ptr<base::Texture2DStorage> owned(texture);
        if (const auto list = idle.lock()) {
            list->push_back({std::move(owned)});
        }
    }

    SolverTexturePool::Lease SolverTexturePool::Acquire(GLenum format, int32_t resolution)
    {
        const auto idle = std::find_if(m_Idle->begin(), m_Idle->end(), [&](const IdleTexture &entry) {
            return entry.texture->GetInternalFormat() == format && entry.texture->GetWidth() == resolution;
        });
        if (idle != m_Idle->end()) {
            Lease lease(idle->texture.release(), Returner{m_Idle});
            m_Idle->erase(idle);
            return lease;
        }

        // Integer textures are incomplete with linear filtering.
        const GLenum filter = base::Texture2DStorage::IsIntegerFormat(format) ? GL_NEAREST : GL_LINEAR;
        auto texture        = std::make_unique<base::Texture2DStorage>();
        texture->Allocate(resolution, resolution, 1, format, filter, filter);
        return Lease(texture.release(), Returner{m_Idle});
    }

    void SolverTexturePool::ReleaseUnused()
    {
        std::erase_if(*m_Idle, [](const IdleTexture &entry) { return !entry.used; });
        for (auto &entry : *m_Idle) {
            entry.used = false;
        }
    }

} // namespace tf3d::generators
