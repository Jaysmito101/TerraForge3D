#include "Generators/HeightfieldPyramid.h"

#include "Base/GLUtils.h"
#include "Data/ApplicationState.h"
#include "Data/ResourceManager.h"
#include "Generators/GeneratorData.h"
#include "Generators/HeightfieldRayQuery.h"
#include "Profiler.h"

#include <algorithm>

namespace tf3d::generators
{

    constexpr int32_t WorkgroupSize = 16;

    HeightfieldPyramid::HeightfieldPyramid(ApplicationState *appState)
        : m_AppState(appState),
          m_RayQuery(appState != nullptr ? appState->resourceManager : nullptr)
    {
        if (m_AppState != nullptr && m_AppState->resourceManager != nullptr) {
            m_Shader = m_AppState->resourceManager->LoadComputeShader("heightfield/minmax_pyramid/compute", true);
        }
    }

    bool HeightfieldPyramid::Rebuild(GeneratorData *heightmap)
    {
        TF3D_PROFILE_SCOPE_DOMAIN("generation/heightfield-pyramid", PerformanceMonitor::Domain::Generation);
        if (heightmap == nullptr || heightmap->GetResolution() <= 0 || !m_Shader)
            return false;

        const int32_t resolution = heightmap->GetResolution();
        const int32_t mipLevels  = base::GetMipLevelCount(resolution);
        m_Texture.Allocate(resolution, resolution, mipLevels, GL_RGBA32F, GL_NEAREST_MIPMAP_NEAREST, GL_NEAREST);

        heightmap->BindAsTexture(0);
        m_Texture.Bind(1);

        m_Shader->Bind();
        m_Shader->SetUniform1i("u_Heightmap", 0);
        m_Shader->SetUniform1i("u_Pyramid", 1);

        int32_t sourceWidth  = resolution;
        int32_t sourceHeight = resolution;
        TF3D_PROFILE_GPU_SCOPE("generation/heightfield-pyramid/gpu");
        for (int32_t level = 0; level < mipLevels; ++level) {
            const bool sourceIsHeightmap = level == 0;
            const int32_t outputWidth    = sourceIsHeightmap ? resolution : std::max(sourceWidth / 2, 1);
            const int32_t outputHeight   = sourceIsHeightmap ? resolution : std::max(sourceHeight / 2, 1);

            m_Shader->SetUniform1i("u_SourceIsHeightmap", sourceIsHeightmap ? 1 : 0);
            m_Shader->SetUniform1i("u_SourceLevel", sourceIsHeightmap ? 0 : level - 1);
            m_Shader->SetUniform2f("u_SourceSize", static_cast<float>(sourceWidth), static_cast<float>(sourceHeight));
            m_Shader->SetUniform2f("u_OutputSize", static_cast<float>(outputWidth), static_cast<float>(outputHeight));
            m_Texture.BindImage(0, GL_WRITE_ONLY, GL_RGBA32F, level);
            base::DispatchOver(outputWidth, outputHeight, WorkgroupSize);

            sourceWidth  = outputWidth;
            sourceHeight = outputHeight;
        }

        m_Shader->Unbind();
        base::BindTexture(1, GL_TEXTURE_2D, 0);
        base::BindTexture(0, GL_TEXTURE_2D, 0);
        m_IsReady = true;
        m_RayQuery.Invalidate();
        return true;
    }

    bool HeightfieldPyramid::IntersectWorldRay(const glm::vec3 &rayOrigin,
                                               const glm::vec3 &rayDirection,
                                               const glm::vec2 &terrainMinimumXZ,
                                               const glm::vec2 &terrainWorldSize,
                                               float terrainHeightOffset,
                                               HeightfieldRayHit &hit,
                                               float heightBias)
    {
        if (!m_IsReady)
            return false;
        return m_RayQuery.Intersect(m_Texture.GetRendererID(), m_Texture.GetMipLevels(), rayOrigin, rayDirection,
                                    terrainMinimumXZ, terrainWorldSize, terrainHeightOffset, hit, heightBias);
    }

} // namespace tf3d::generators
