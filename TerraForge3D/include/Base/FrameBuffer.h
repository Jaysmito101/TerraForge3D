#pragma once

#include <glad/gl.h>

#include <cstdint>
#include <vector>

namespace tf3d::base
{
    class FrameBuffer
    {

    public:
        FrameBuffer(int width, int height, uint32_t colorFormat = GL_RGBA16F,
                    uint32_t depthFormat = GL_DEPTH_COMPONENT24);
        ~FrameBuffer();
        FrameBuffer(const FrameBuffer &)            = delete;
        FrameBuffer &operator=(const FrameBuffer &) = delete;

        void Begin();
        bool DownloadColorToU8(std::vector<uint8_t> &pixels, bool flipVertically = true) const;

        inline uint32_t GetColorTexture() const
        {
            return colorTexture;
        }
        inline uint32_t GetDepthTexture() const
        {
            return depthTexture;
        }
        inline uint32_t GetRendererID() const
        {
            return fbo;
        }
        inline int GetWidth() const
        {
            return width;
        }
        inline int GetHeight() const
        {
            return height;
        }

    private:
        uint32_t colorTexture = 0;
        uint32_t depthTexture = 0;
        uint32_t fbo          = 0;
        int width, height;
    };

} // namespace tf3d::base
using tf3d::base::FrameBuffer;
