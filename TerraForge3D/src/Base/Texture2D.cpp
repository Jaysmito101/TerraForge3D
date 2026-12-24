#include "Texture2D.h"
#include "Base/GLUtils.h"
#include "Base/Logging/Logger.h"
#include <iostream>

#pragma warning(push, 0)
#define STB_IMAGE_IMPLEMENTATION
#include <stb/stb_image.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb/stb_image_write.h"
#include <avir/avir.h>
#include <glad/gl.h>
#pragma warning(pop)

namespace tf3d::base
{

    Texture2D::Texture2D(uint32_t width, uint32_t height)
        : m_Width(width), m_Height(height)
    {
        m_Data = new unsigned char[width * height * 3];
    }

    Texture2D::Texture2D(const std::string path, bool preserveData, bool readAlpha, bool loadAs16Bit)
        : m_Path(path)
    {
        int width, height, channels;
        stbi_set_flip_vertically_on_load(0);

        void *data = loadAs16Bit
                         ? static_cast<void *>(stbi_load_16(path.c_str(), &width, &height, &channels, 1))
                         : static_cast<void *>(stbi_load(path.c_str(), &width, &height, &channels, readAlpha ? 4 : 3));
        if (data == nullptr) {
            TF3D_LOG_ERROR("Failed to load texture '{}'", path);
            return;
        }

        m_IsLoaded = true;
        m_Width    = width;
        m_Height   = height;
        if (loadAs16Bit)
            Upload(GL_R16, GL_RED, GL_UNSIGNED_SHORT, data, GL_CLAMP_TO_EDGE);
        else if (readAlpha)
            Upload(GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, data, GL_REPEAT);
        else
            Upload(GL_RGB8, GL_RGB, GL_UNSIGNED_BYTE, data, GL_REPEAT);

        if (preserveData)
            m_Data = static_cast<unsigned char *>(data);
        else
            stbi_image_free(data);
    }

    Texture2D::~Texture2D()
    {
        if (m_RendererID != 0)
            glDeleteTextures(1, &m_RendererID);
    }

    void Texture2D::Upload(uint32_t internalFormat, uint32_t format, uint32_t type, const void *data, int32_t wrap)
    {
        if (m_RendererID != 0)
            glDeleteTextures(1, &m_RendererID);
        m_RendererID = CreateTexture2D(internalFormat, m_Width, m_Height, GL_LINEAR, 1, wrap);
        glBindTexture(GL_TEXTURE_2D, m_RendererID);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, m_Width, m_Height, format, type, data);
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    void Texture2D::SetData(void *data, uint32_t size, bool alpha)
    {
        if (alpha)
            Upload(GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, data, GL_REPEAT);
        else
            Upload(GL_RGB8, GL_RGB, GL_UNSIGNED_BYTE, data, GL_REPEAT);
    }

    void Texture2D::DeleteData()
    {
        if (m_Data) {
            stbi_image_free(m_Data);
        }
    }

    int32_t Texture2D::Bind(uint32_t slot) const
    {
        BindTexture(slot, GL_TEXTURE_2D, m_RendererID);
        return static_cast<int32_t>(slot);
    }

    void Texture2D::Resize(int width, int height, bool resetOpenGL)
    {
        if (m_Width == width && m_Height == height) {
            return;
        }

        if (!m_Data) {
            return;
        }

        unsigned char *data = (unsigned char *)malloc(width * height * 3 * sizeof(unsigned char));
        if (!data)
            return; // TODO: error handling
        memset(data, 0, width * height * 3 * sizeof(unsigned char));
        avir::CImageResizer<> ImageResizer(8);
        ImageResizer.resizeImage(m_Data, m_Width, m_Height, 0, data, width, height, 3, 0);

        if (data) {
            if (m_Data) {
                delete m_Data;
            }

            m_Data   = data;
            m_Width  = width;
            m_Height = height;

            if (resetOpenGL)
                Upload(GL_RGB8, GL_RGB, GL_UNSIGNED_BYTE, data, GL_REPEAT);
        }
    }

    unsigned char *Texture2D::GetData()
    {
        if (m_Data) {
            return m_Data;
        }

        else {
            return nullptr;
        }
    }

} // namespace tf3d::base
