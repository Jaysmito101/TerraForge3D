#include "Base/GLUtils.h"

#include "Profiler.h"

#include <algorithm>

namespace tf3d::base
{
    int32_t GetMipLevelCount(int32_t size)
    {
        int32_t levels = 1;
        for (; size > 1; size >>= 1)
            ++levels;
        return levels;
    }

    uint32_t CreateTexture2D(uint32_t format, int32_t width, int32_t height, int32_t filter,
                             int32_t levels, int32_t wrap)
    {
        int32_t minFilter = filter;
        if (levels > 1)
            minFilter = filter == GL_LINEAR ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_NEAREST;

        uint32_t texture = 0;
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexStorage2D(GL_TEXTURE_2D, levels, format, width, height);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, minFilter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
        glBindTexture(GL_TEXTURE_2D, 0);
        return texture;
    }

    uint32_t CreateTexture3D(uint32_t format, int32_t width, int32_t height, int32_t depth, int32_t filter,
                             int32_t wrap)
    {
        uint32_t texture = 0;
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_3D, texture);
        glTexStorage3D(GL_TEXTURE_3D, 1, format, width, height, depth);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, filter);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, filter);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, wrap);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, wrap);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, wrap);
        glBindTexture(GL_TEXTURE_3D, 0);
        return texture;
    }

    void BindTexture(uint32_t slot, uint32_t target, uint32_t texture)
    {
        glActiveTexture(GL_TEXTURE0 + slot);
        glBindTexture(target, texture);
    }

    uint32_t CreateFramebuffer(uint32_t colorTexture, uint32_t depthTexture)
    {
        uint32_t framebuffer = 0;
        glGenFramebuffers(1, &framebuffer);
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTexture, 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depthTexture, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return framebuffer;
    }

    std::vector<uint8_t> ReadFramebufferRGB8(uint32_t framebuffer, int32_t width, int32_t height, bool flipVertically)
    {
        if (width <= 0 || height <= 0)
            return {};

        const size_t rowSize = static_cast<size_t>(width) * 3;
        std::vector<uint8_t> pixels(rowSize * static_cast<size_t>(height));

        GLint previousFramebuffer   = 0;
        GLint previousPackAlignment = 4;
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previousFramebuffer);
        glGetIntegerv(GL_PACK_ALIGNMENT, &previousPackAlignment);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer);
        glReadBuffer(GL_COLOR_ATTACHMENT0);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
        glPixelStorei(GL_PACK_ALIGNMENT, previousPackAlignment);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, previousFramebuffer);

        if (flipVertically) {
            for (int32_t row = 0; row < height / 2; ++row) {
                const auto top    = pixels.begin() + row * rowSize;
                const auto bottom = pixels.begin() + (height - row - 1) * rowSize;
                std::swap_ranges(top, top + rowSize, bottom);
            }
        }
        return pixels;
    }

    void DispatchOver(int32_t width, int32_t height, int32_t groupSize, int32_t groupsZ)
    {
        glDispatchCompute((width + groupSize - 1) / groupSize, (height + groupSize - 1) / groupSize, groupsZ);
        TF3D_PROFILE_COUNTER_DOMAIN("gpu/dispatches", 1.0, PerformanceMonitor::Domain::Gpu);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_UPDATE_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
    }
} // namespace tf3d::base
