#pragma once

#include "Base/Base.h"
#include "Base/Texture2DStorage.h"

#include <cstdint>

TF3D_FWD_DEC_CLASS(ApplicationState, tf3d::data)
TF3D_FWD_DEC_CLASS(ComputeShader, tf3d::base)
TF3D_FWD_DEC_CLASS(HeightfieldPyramid, tf3d::generators)

namespace tf3d::renderer
{
    class TerrainCavityCache
    {
    public:
        explicit TerrainCavityCache(ApplicationState *appState);

        bool Update(HeightfieldPyramid *heightPyramid, uint64_t terrainRevision,
                    float terrainWorldSize, float cavityScale);
        void Bind(uint32_t textureSlot) const;

        inline bool IsReady() const
        {
            return m_IsReady;
        }

    private:
        ApplicationState *m_AppState = nullptr;
        std::optional<ComputeShader> m_Shader;
        base::Texture2DStorage m_Texture;
        bool m_IsReady             = false;
        uint64_t m_TerrainRevision = 0;
        float m_TerrainWorldSize   = 0.0f;
        float m_CavityScale        = 0.0f;
    };
} // namespace tf3d::renderer
