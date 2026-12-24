#pragma once

#include <glad/gl.h>

#include <cstdint>
#include <vector>

namespace tf3d::base
{
    int32_t GetMipLevelCount(int32_t size);

    uint32_t CreateTexture2D(uint32_t format, int32_t width, int32_t height, int32_t filter,
                             int32_t levels = 1, int32_t wrap = GL_CLAMP_TO_EDGE);

    uint32_t CreateTexture3D(uint32_t format, int32_t width, int32_t height, int32_t depth, int32_t filter,
                             int32_t wrap = GL_CLAMP_TO_EDGE);

    void BindTexture(uint32_t slot, uint32_t target, uint32_t texture);

    uint32_t CreateFramebuffer(uint32_t colorTexture, uint32_t depthTexture = 0);

    std::vector<uint8_t> ReadFramebufferRGB8(uint32_t framebuffer, int32_t width, int32_t height,
                                             bool flipVertically = true);

    void DispatchOver(int32_t width, int32_t height, int32_t groupSize = 8, int32_t groupsZ = 1);
} // namespace tf3d::base
