#include "Renderer/TerrainSelfShadow.h"

#include "Base/GLUtils.h"
#include "Data/ApplicationState.h"
#include "Data/ResourceManager.h"
#include "Generators/GeneratorData.h"
#include "Generators/HeightfieldPyramid.h"
#include "Profiler.h"

#include <algorithm>

namespace tf3d::renderer
{

    namespace
    {
        constexpr int32_t WorkgroupSize           = 8;
        constexpr int32_t MaximumShadowResolution = 2048;
        constexpr int32_t TargetSunSamples        = 64;
    } // namespace

    TerrainSelfShadow::TerrainSelfShadow(ApplicationState *appState)
        : m_AppState(appState)
    {
        if (m_AppState != nullptr && m_AppState->resourceManager != nullptr) {
            m_Shader = m_AppState->resourceManager->LoadComputeShader("heightfield/self_shadow/compute", true);
        }
    }

    bool TerrainSelfShadow::Update(GeneratorData *heightmap, HeightfieldPyramid *heightPyramid,
                                   uint64_t terrainRevision, const glm::vec3 &sunDirection,
                                   float sunAngularRadius, float terrainWorldSize)
    {
        TF3D_PROFILE_SCOPE_DOMAIN("renderer/cache/terrain-self-shadow/update", PerformanceMonitor::Domain::Renderer);
        if (heightmap == nullptr || heightPyramid == nullptr || !heightPyramid->IsReady() ||
            heightmap->GetResolution() <= 0 || !m_Shader) {
            return false;
        }

        const float directionLength = glm::length(sunDirection);
        if (directionLength <= 0.000001f || terrainWorldSize <= 0.000001f)
            return false;

        const glm::vec3 normalizedSunDirection = sunDirection / directionLength;
        const int32_t resolution               = std::min(heightmap->GetResolution(), MaximumShadowResolution);
        const bool requiresRebuild             = !m_IsReady ||
                                     m_TerrainRevision != terrainRevision ||
                                     glm::length(normalizedSunDirection - m_SunDirection) > 0.00001f ||
                                     std::abs(m_SunAngularRadius - sunAngularRadius) > 0.00001f ||
                                     std::abs(m_TerrainWorldSize - terrainWorldSize) > 0.00001f ||
                                     m_Texture.GetWidth() != resolution;
        const int32_t targetSamples = sunAngularRadius > 0.0f ? TargetSunSamples : 1;
        const int32_t sampleStart   = requiresRebuild ? 0 : m_SunSamples;
        if (sampleStart >= targetSamples)
            return false;

        const int32_t samplesPerUpdate = resolution > 1024 ? 2 : 4;
        const int32_t sampleCount      = sampleStart == 0 ? 1 : std::min(samplesPerUpdate, targetSamples - sampleStart);

        m_Texture.Allocate(resolution, resolution, base::GetMipLevelCount(resolution), GL_R16,
                           GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR);

        heightmap->BindAsTexture(0);
        base::BindTexture(1, GL_TEXTURE_2D, heightPyramid->GetRendererID());

        m_Shader->Bind();
        m_Shader->SetUniform1i("u_Heightmap", 0);
        m_Shader->SetUniform1i("u_HeightPyramid", 1);
        m_Shader->SetUniform1i("u_PyramidLevels", heightPyramid->GetMipLevels());
        m_Shader->SetUniform1i("u_OutputResolution", resolution);
        m_Shader->SetUniform3f("u_LightDirection", -normalizedSunDirection);
        m_Shader->SetUniform2f("u_TerrainWorldSize", terrainWorldSize, terrainWorldSize);
        m_Shader->SetUniform1f("u_SunAngularRadius", sunAngularRadius);
        m_Shader->SetUniform1i("u_SampleStart", sampleStart);
        m_Shader->SetUniform1i("u_SampleCount", sampleCount);
        m_Shader->SetUniform1f("u_HeightBias", std::max(0.001f, terrainWorldSize / static_cast<float>(resolution) * 1.5f));

        {
            TF3D_PROFILE_GPU_SCOPE("renderer/cache/terrain-self-shadow/dispatch");
            m_Texture.BindImage(0, GL_READ_WRITE, GL_R16);
            base::DispatchOver(resolution, resolution, WorkgroupSize);
        }
        {
            TF3D_PROFILE_GPU_SCOPE("renderer/cache/terrain-self-shadow/mipmap");
            m_Texture.Bind(0);
            glGenerateMipmap(GL_TEXTURE_2D);
            TF3D_PROFILE_COUNTER_DOMAIN("gpu/mipmap-generations", 1.0, PerformanceMonitor::Domain::Gpu);
            glMemoryBarrier(GL_TEXTURE_UPDATE_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
        }

        m_Shader->Unbind();
        base::BindTexture(1, GL_TEXTURE_2D, 0);
        base::BindTexture(0, GL_TEXTURE_2D, 0);

        m_TerrainRevision  = terrainRevision;
        m_SunDirection     = normalizedSunDirection;
        m_SunAngularRadius = sunAngularRadius;
        m_TerrainWorldSize = terrainWorldSize;
        m_SunSamples       = sampleStart + sampleCount;
        m_IsReady          = true;
        return true;
    }

    void TerrainSelfShadow::Bind(uint32_t textureSlot) const
    {
        if (m_IsReady)
            m_Texture.Bind(textureSlot);
    }

} // namespace tf3d::renderer
