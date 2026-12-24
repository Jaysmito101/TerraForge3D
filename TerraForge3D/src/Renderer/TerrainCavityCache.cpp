#include "Renderer/TerrainCavityCache.h"

#include "Base/GLUtils.h"
#include "Data/ApplicationState.h"
#include "Data/ResourceManager.h"
#include "Generators/HeightfieldPyramid.h"
#include "Profiler.h"

#include <algorithm>

namespace tf3d::renderer
{
    namespace
    {
        constexpr int32_t WorkgroupSize     = 8;
        constexpr int32_t MaximumResolution = 2048;
    } // namespace

    TerrainCavityCache::TerrainCavityCache(ApplicationState *appState)
        : m_AppState(appState)
    {
        if (m_AppState != nullptr && m_AppState->resourceManager != nullptr)
            m_Shader = m_AppState->resourceManager->LoadComputeShader("heightfield/cavity/compute", true);
    }

    bool TerrainCavityCache::Update(HeightfieldPyramid *heightPyramid, uint64_t terrainRevision,
                                    float terrainWorldSize, float cavityScale)
    {
        TF3D_PROFILE_SCOPE_DOMAIN("renderer/cache/terrain-cavity/update", PerformanceMonitor::Domain::Renderer);
        if (heightPyramid == nullptr || !heightPyramid->IsReady() || !m_Shader || terrainWorldSize <= 0.000001f)
            return false;

        const int32_t resolution = std::clamp(heightPyramid->GetResolution(), 1, MaximumResolution);
        if (m_IsReady && m_TerrainRevision == terrainRevision && m_Texture.GetWidth() == resolution &&
            m_TerrainWorldSize == terrainWorldSize && m_CavityScale == cavityScale)
            return false;

        m_Texture.Allocate(resolution, resolution, base::GetMipLevelCount(resolution), GL_R16F,
                           GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR);
        base::BindTexture(0, GL_TEXTURE_2D, heightPyramid->GetRendererID());
        m_Shader->Bind();
        m_Shader->SetUniform1i("u_HeightPyramid", 0);
        m_Shader->SetUniform1i("u_PyramidLevels", heightPyramid->GetMipLevels());
        m_Shader->SetUniform1i("u_OutputResolution", resolution);
        m_Shader->SetUniform1f("u_TerrainWorldSize", terrainWorldSize);
        m_Shader->SetUniform1f("u_CavityScale", cavityScale);
        {
            TF3D_PROFILE_GPU_SCOPE("renderer/cache/terrain-cavity/dispatch");
            m_Texture.BindImage(0, GL_WRITE_ONLY, GL_R16F);
            base::DispatchOver(resolution, resolution, WorkgroupSize);
            m_Texture.Bind(0);
            glGenerateMipmap(GL_TEXTURE_2D);
            glMemoryBarrier(GL_TEXTURE_UPDATE_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
        }
        m_Shader->Unbind();
        glBindTexture(GL_TEXTURE_2D, 0);

        m_TerrainRevision  = terrainRevision;
        m_TerrainWorldSize = terrainWorldSize;
        m_CavityScale      = cavityScale;
        m_IsReady          = true;
        return true;
    }

    void TerrainCavityCache::Bind(uint32_t textureSlot) const
    {
        if (m_IsReady)
            m_Texture.Bind(textureSlot);
    }
} // namespace tf3d::renderer
