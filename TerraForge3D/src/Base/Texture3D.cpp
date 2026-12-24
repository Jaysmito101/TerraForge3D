#include "Base/Texture3D.h"

#include "Base/GLUtils.h"

namespace tf3d::base
{
    Texture3D::~Texture3D()
    {
        Release();
    }

    void Texture3D::Create(uint32_t format, int32_t width, int32_t height, int32_t depth, int32_t filter, int32_t wrap)
    {
        Release();
        m_RendererID = CreateTexture3D(format, width, height, depth, filter, wrap);
        m_Format     = format;
    }

    void Texture3D::Release()
    {
        if (m_RendererID != 0)
            glDeleteTextures(1, &m_RendererID);
        m_RendererID = 0;
        m_Format     = 0;
    }

    void Texture3D::Bind(uint32_t slot) const
    {
        BindTexture(slot, GL_TEXTURE_3D, m_RendererID);
    }

    void Texture3D::BindImage(uint32_t imageUnit, uint32_t access) const
    {
        glBindImageTexture(imageUnit, m_RendererID, 0, GL_TRUE, 0, access, m_Format);
    }
} // namespace tf3d::base
