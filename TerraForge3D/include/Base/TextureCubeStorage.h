#pragma once

#include <cstdint>
#include <glad/gl.h>

namespace tf3d::base
{
    class TextureCubeStorage
    {
    public:
        TextureCubeStorage() = default;
        ~TextureCubeStorage();

        TextureCubeStorage(const TextureCubeStorage &)            = delete;
        TextureCubeStorage &operator=(const TextureCubeStorage &) = delete;

        void Allocate(int32_t size, int32_t mipLevels, uint32_t internalFormat);
        void Release();

        void Bind(uint32_t slot = 0) const;
        void BindImage(uint32_t imageUnit, uint32_t access, int32_t level = 0) const;

        inline uint32_t GetRendererID() const
        {
            return m_RendererID;
        }

        inline int32_t GetSize() const
        {
            return m_Size;
        }

        inline int32_t GetMipLevels() const
        {
            return m_MipLevels;
        }

        inline bool IsValid() const
        {
            return m_RendererID != 0;
        }

    private:
        uint32_t m_RendererID     = 0;
        int32_t m_Size            = 0;
        int32_t m_MipLevels       = 0;
        uint32_t m_InternalFormat = 0;
    };
} // namespace tf3d::base
