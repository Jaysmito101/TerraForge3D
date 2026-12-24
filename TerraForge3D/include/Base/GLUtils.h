#pragma once

#include <glad/gl.h>

#include <cstdint>

namespace tf3d::base
{
    int32_t GetMipLevelCount(int32_t size);

    uint32_t CreateTexture2D(uint32_t format, int32_t width, int32_t height, int32_t filter,
                             int32_t levels = 1, int32_t wrap = GL_CLAMP_TO_EDGE);

    uint32_t CreateFramebuffer(uint32_t colorTexture, uint32_t depthTexture = 0);
} // namespace tf3d::base
