#include "FrameBuffer.h"
#include "GLUtils.h"
#include "Profiler.h"

#include <glad/gl.h>

#include <algorithm>

namespace tf3d::base
{

    FrameBuffer::FrameBuffer(int w, int h, uint32_t colorFormat, uint32_t depthFormat)
        : width(w), height(h)
    {
        TF3D_PROFILE_SCOPE_DOMAIN("renderer/framebuffer/allocate", PerformanceMonitor::Domain::Resource);
        TF3D_PROFILE_VALUE_DOMAIN("renderer/framebuffer/size", static_cast<uint64_t>(std::max(w, 0)),
                                  static_cast<uint64_t>(std::max(h, 0)), 0, PerformanceMonitor::Domain::Resource);
        colorTexture = CreateTexture2D(colorFormat, w, h, GL_LINEAR);
        if (depthFormat != 0)
            depthTexture = CreateTexture2D(depthFormat, w, h, GL_NEAREST);
        fbo = CreateFramebuffer(colorTexture, depthTexture);
    }

    FrameBuffer::~FrameBuffer()
    {
        glDeleteFramebuffers(1, &fbo);
        glDeleteTextures(1, &colorTexture);
        glDeleteTextures(1, &depthTexture);
    }

    void FrameBuffer::Begin()
    {
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glViewport(0, 0, width, height);
    }

    bool FrameBuffer::DownloadColorToU8(std::vector<uint8_t> &pixels, bool flipVertically) const
    {
        TF3D_PROFILE_SCOPE_DOMAIN("renderer/readback/viewport-color", PerformanceMonitor::Domain::Wait);
        TF3D_PROFILE_GPU_SCOPE("renderer/readback/viewport-color/gpu");
        pixels = ReadFramebufferRGB8(fbo, width, height, flipVertically);
        TF3D_PROFILE_VALUE_DOMAIN("renderer/readback/viewport-color-bytes",
                                  static_cast<uint64_t>(pixels.size()), 0, 0,
                                  PerformanceMonitor::Domain::Wait);
        return !pixels.empty();
    }

} // namespace tf3d::base
