#pragma once

#include "Base/Base.h"
#include "Base/Texture2DStorage.h"

#include <cstdint>

TF3D_FWD_DEC_CLASS(ApplicationState, tf3d::data)
TF3D_FWD_DEC_CLASS(ComputeShader, tf3d::base)
TF3D_FWD_DEC_CLASS(GeneratorData, tf3d::generators)
TF3D_FWD_DEC_CLASS(HeightfieldPyramid, tf3d::generators)

namespace tf3d::renderer
{
    class TerrainSelfShadow
    {
    public:
        explicit TerrainSelfShadow(ApplicationState *appState);

        bool Update(GeneratorData *heightmap, HeightfieldPyramid *heightPyramid,
                    uint64_t terrainRevision, const glm::vec3 &sunDirection, float sunAngularRadius,
                    float terrainWorldSize);
        void Bind(uint32_t textureSlot) const;

        inline uint32_t GetRendererID() const
        {
            return m_Texture.GetRendererID();
        }
        inline int32_t GetResolution() const
        {
            return m_Texture.GetWidth();
        }
        inline bool IsReady() const
        {
            return m_IsReady;
        }
        inline uint64_t GetTerrainRevision() const
        {
            return m_TerrainRevision;
        }

    private:
        ApplicationState *m_AppState = nullptr;
        std::optional<ComputeShader> m_Shader;
        base::Texture2DStorage m_Texture;
        bool m_IsReady             = false;
        uint64_t m_TerrainRevision = 0;
        glm::vec3 m_SunDirection   = glm::vec3(0.0f);
        float m_SunAngularRadius   = 0.0f;
        float m_TerrainWorldSize   = 0.0f;
        int32_t m_SunSamples       = 0;
    };

} // namespace tf3d::renderer
