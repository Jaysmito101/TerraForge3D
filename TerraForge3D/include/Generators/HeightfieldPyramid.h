#pragma once

#include "Base/Base.h"
#include "Base/Texture2DStorage.h"
#include "Generators/HeightfieldRayQuery.h"

#include <cstdint>

namespace tf3d::data
{
    class ApplicationState;
}
using tf3d::data::ApplicationState;

namespace tf3d::generators
{

    class GeneratorData;

    class HeightfieldPyramid
    {
    public:
        explicit HeightfieldPyramid(ApplicationState *appState);

        bool Rebuild(GeneratorData *heightmap);

        bool IntersectWorldRay(const glm::vec3 &rayOrigin,
                               const glm::vec3 &rayDirection,
                               const glm::vec2 &terrainMinimumXZ,
                               const glm::vec2 &terrainWorldSize,
                               float terrainHeightOffset,
                               HeightfieldRayHit &hit,
                               float heightBias = 0.0001f);

        inline uint32_t GetRendererID() const
        {
            return m_Texture.GetRendererID();
        }
        inline int32_t GetResolution() const
        {
            return m_Texture.GetWidth();
        }
        inline int32_t GetMipLevels() const
        {
            return m_Texture.GetMipLevels();
        }
        inline bool IsReady() const
        {
            return m_IsReady;
        }

    private:
        data::ApplicationState *m_AppState = nullptr;
        std::optional<base::ComputeShader> m_Shader;
        HeightfieldRayQuery m_RayQuery;
        base::Texture2DStorage m_Texture;
        bool m_IsReady = false;
    };

} // namespace tf3d::generators
using tf3d::generators::HeightfieldPyramid;
