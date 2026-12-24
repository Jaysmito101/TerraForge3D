#pragma once

#include "Base/Texture2DStorage.h"

#include <glad/gl.h>

#include <cstdint>
#include <memory>
#include <vector>

namespace tf3d::generators
{

    class SolverTexturePool
    {
        struct IdleTexture {
            std::unique_ptr<base::Texture2DStorage> texture;
            bool used = true;
        };
        using IdleList = std::vector<IdleTexture>;

    public:
        struct Returner {
            std::weak_ptr<IdleList> idle;
            void operator()(base::Texture2DStorage *texture) const;
        };
        using Lease = std::unique_ptr<base::Texture2DStorage, Returner>;

        SolverTexturePool() = default;

        SolverTexturePool(const SolverTexturePool &)            = delete;
        SolverTexturePool &operator=(const SolverTexturePool &) = delete;

        Lease Acquire(GLenum format, int32_t resolution);

        // Frees every idle texture that was not leased since the previous call.
        void ReleaseUnused();

    private:
        std::shared_ptr<IdleList> m_Idle = std::make_shared<IdleList>();
    };

} // namespace tf3d::generators
