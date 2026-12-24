#pragma once

#include <glad/gl.h>

#include <cstdint>

namespace tf3d::base
{
    class Texture3D
    {
    public:
        Texture3D() = default;
        ~Texture3D();

        Texture3D(const Texture3D &)            = delete;
        Texture3D &operator=(const Texture3D &) = delete;

        void Create(uint32_t format, int32_t width, int32_t height, int32_t depth,
                    int32_t filter, int32_t wrap = GL_CLAMP_TO_EDGE);
        void Release();

        void Bind(uint32_t slot = 0) const;
        void BindImage(uint32_t imageUnit, uint32_t access) const;

        inline uint32_t GetRendererID() const
        {
            return m_RendererID;
        }

        inline bool IsValid() const
        {
            return m_RendererID != 0;
        }

    private:
        uint32_t m_RendererID = 0;
        uint32_t m_Format     = 0;
    };
} // namespace tf3d::base
