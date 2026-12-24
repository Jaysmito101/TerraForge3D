#include "Base/TextureCubeStorage.h"

#include "Base/GLUtils.h"

namespace tf3d::base
{
    TextureCubeStorage::~TextureCubeStorage()
    {
        Release();
    }

    void TextureCubeStorage::Allocate(int32_t size, int32_t mipLevels, uint32_t internalFormat)
    {
        if (m_RendererID != 0 && m_Size == size && m_MipLevels == mipLevels && m_InternalFormat == internalFormat)
            return;

        Release();
        glGenTextures(1, &m_RendererID);
        glBindTexture(GL_TEXTURE_CUBE_MAP, m_RendererID);
        glTexStorage2D(GL_TEXTURE_CUBE_MAP, mipLevels, internalFormat, size, size);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, mipLevels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_CUBE_MAP, 0);

        m_Size           = size;
        m_MipLevels      = mipLevels;
        m_InternalFormat = internalFormat;
    }

    void TextureCubeStorage::Release()
    {
        if (m_RendererID != 0)
            glDeleteTextures(1, &m_RendererID);
        m_RendererID     = 0;
        m_Size           = 0;
        m_MipLevels      = 0;
        m_InternalFormat = 0;
    }

    void TextureCubeStorage::Bind(uint32_t slot) const
    {
        BindTexture(slot, GL_TEXTURE_CUBE_MAP, m_RendererID);
    }

    void TextureCubeStorage::BindImage(uint32_t imageUnit, uint32_t access, int32_t level) const
    {
        glBindImageTexture(imageUnit, m_RendererID, level, GL_TRUE, 0, access, m_InternalFormat);
    }
} // namespace tf3d::base
