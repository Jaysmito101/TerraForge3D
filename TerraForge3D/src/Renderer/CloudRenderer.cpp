#include "Renderer/CloudRenderer.h"

#include "Base/GLUtils.h"
#include "Data/ApplicationState.h"
#include "Data/ResourceManager.h"
#include "Generators/GenerationManager.h"
#include "Generators/HeightfieldPyramid.h"
#include "Profiler.h"
#include "Utils/Utils.h"

#include <algorithm>

#include <glm/gtc/matrix_inverse.hpp>

namespace tf3d::renderer
{
    namespace
    {
        constexpr int32_t NoiseSize      = 128;
        constexpr int32_t TerrainSize    = 512;
        constexpr int32_t ShadowSize     = 512;
        constexpr float MinimumSunHeight = 0.12f;
    } // namespace

    uint64_t CloudSettings::GetVolumeHash() const
    {
        uint64_t hash = 14695981039346656037ull;
        for (float value : {coverage, extinction, size, bottom, top, extent, offset.x, offset.y, offset.z}) {
            HashCombine64(hash, QuantizeFloatForHash(value));
        }
        return hash;
    }

    CloudRenderer::CloudRenderer(ApplicationState *appState)
        : m_AppState(appState)
    {
        ReloadShaders();
    }

    void CloudRenderer::ReloadShaders()
    {
        auto *resources   = m_AppState->resourceManager;
        m_NoiseShader     = resources->LoadComputeShader("clouds/noise", true);
        m_TerrainShader   = resources->LoadComputeShader("clouds/terrain", true);
        m_ShadowShader    = resources->LoadComputeShader("clouds/shadow", true);
        m_RenderShader    = resources->LoadComputeShader("clouds/render", true);
        m_CompositeShader = resources->LoadComputeShader("clouds/composite", true);
        m_NoiseTexture.Release();
        m_TerrainHash = 0;
        m_ShadowReady = false;
    }

    bool CloudRenderer::EnsureNoise()
    {
        if (m_NoiseTexture.IsValid())
            return true;
        if (!m_NoiseShader)
            return false;

        TF3D_PROFILE_GPU_SCOPE("renderer/clouds/noise");
        m_NoiseTexture.Create(GL_RG8, NoiseSize, NoiseSize, NoiseSize, GL_LINEAR, GL_REPEAT);
        m_NoiseShader->Bind();
        m_NoiseTexture.BindImage(0, GL_WRITE_ONLY);
        base::DispatchOver(NoiseSize, NoiseSize, 8, NoiseSize / 8);
        return true;
    }

    void CloudRenderer::UpdateTerrain(const glm::vec3 &toSun)
    {
        const auto *generation   = m_AppState->generationManager;
        const auto *pyramid      = generation->GetHeightPyramid();
        const auto &statistics   = generation->GetFieldStatisticsResult();
        const auto *model        = m_AppState->mainModel;
        const bool hasTerrain    = pyramid != nullptr && pyramid->IsReady() && model != nullptr && model->isGeneratedPlane;
        const float heightOffset = hasTerrain ? std::max(model->planeSolidDepth, 0.0001f) - (statistics.valid ? statistics.minimum : 0.0f) : 0.0f;
        m_TerrainSize            = std::max(std::abs(m_AppState->mainMap.tileSize) * 2.0f, 0.0001f);

        uint64_t hash = 14695981039346656037ull;
        HashCombine64(hash, hasTerrain ? generation->GetTerrainRevision() + 1 : 0);
        for (float value : {heightOffset, m_TerrainSize, toSun.x, toSun.y, toSun.z}) {
            HashCombine64(hash, QuantizeFloatForHash(value));
        }
        if (m_TerrainTexture.IsValid() && hash == m_TerrainHash) {
            return;
        }

        TF3D_PROFILE_GPU_SCOPE("renderer/clouds/terrain");
        m_TerrainTexture.Allocate(TerrainSize, TerrainSize, 1, GL_RG32F, GL_LINEAR, GL_LINEAR);
        m_TerrainShader->Bind();
        base::BindTexture(0, GL_TEXTURE_2D, hasTerrain ? pyramid->GetRendererID() : 0);
        m_TerrainShader->SetUniform1i("u_HeightPyramid", 0);
        m_TerrainShader->SetUniform1i("u_HasTerrain", hasTerrain ? 1 : 0);
        m_TerrainShader->SetUniform1f("u_TerrainHeightOffset", heightOffset);
        m_TerrainShader->SetUniform1f("u_TerrainWorldSize", m_TerrainSize);
        m_TerrainShader->SetUniform3f("u_ToSun", toSun);
        m_TerrainTexture.BindImage(0, GL_WRITE_ONLY, GL_RG32F);
        base::DispatchOver(TerrainSize, TerrainSize, 8);
        base::BindTexture(0, GL_TEXTURE_2D, 0);
        m_TerrainHash = hash;
    }

    void CloudRenderer::ApplyVolume(base::ShaderCore &shader, uint32_t textureSlot) const
    {
        m_NoiseTexture.Bind(textureSlot);
        shader.SetUniform1i("u_CloudNoise", static_cast<int32_t>(textureSlot));
        shader.SetUniform1f("u_CloudCoverage", m_Settings.coverage);
        shader.SetUniform1f("u_CloudExtinction", m_Settings.extinction);
        shader.SetUniform1f("u_CloudSize", m_Settings.size);
        shader.SetUniform1f("u_CloudBottom", m_Settings.bottom);
        shader.SetUniform1f("u_CloudTop", m_Settings.top);
        shader.SetUniform1f("u_CloudExtent", m_Settings.extent);
        shader.SetUniform3f("u_CloudOffset", m_Settings.offset);
        m_TerrainTexture.Bind(textureSlot + 1);
        shader.SetUniform1i("u_CloudTerrain", static_cast<int32_t>(textureSlot + 1));
        shader.SetUniform1f("u_CloudTerrainSize", m_TerrainSize);
    }

    void CloudRenderer::Update(const CloudSettings &settings, const glm::vec3 &toSun)
    {
        m_Settings = settings;
        m_ToSun    = toSun;
        if (settings.enabled && m_TerrainShader)
            UpdateTerrain(toSun);
        if (!settings.enabled || settings.shadowStrength <= 0.0f || toSun.y <= 0.0f || !m_ShadowShader || !EnsureNoise()) {
            m_ShadowReady = false;
            return;
        }

        const glm::vec3 shadowSun = glm::normalize(glm::vec3(toSun.x, std::max(toSun.y, MinimumSunHeight), toSun.z));
        uint64_t hash             = settings.GetVolumeHash();
        HashCombine64(hash, m_TerrainHash);
        for (float value : {shadowSun.x, shadowSun.y, shadowSun.z}) {
            HashCombine64(hash, QuantizeFloatForHash(value));
        }

        if (m_ShadowReady && hash == m_ShadowHash) {
            return;
        }

        TF3D_PROFILE_GPU_SCOPE("renderer/clouds/shadow");
        m_ShadowTexture.Allocate(ShadowSize, ShadowSize, 1, GL_RGBA16F, GL_LINEAR, GL_LINEAR);
        m_ShadowHalfSize = settings.extent + (settings.top - settings.bottom) * glm::length(glm::vec2(shadowSun.x, shadowSun.z)) / shadowSun.y;
        m_ShadowShader->Bind();
        ApplyVolume(*m_ShadowShader, 0);
        m_ShadowShader->SetUniform3f("u_ToSun", shadowSun);
        m_ShadowShader->SetUniform1f("u_HalfSize", m_ShadowHalfSize);
        m_ShadowTexture.BindImage(0, GL_WRITE_ONLY, GL_RGBA16F);
        base::DispatchOver(ShadowSize, ShadowSize, 16);
        base::BindTexture(0, GL_TEXTURE_3D, 0);
        base::BindTexture(1, GL_TEXTURE_2D, 0);
        m_ShadowHash  = hash;
        m_ToSun       = shadowSun;
        m_ShadowReady = true;
    }

    void CloudRenderer::ApplyShadow(base::ShaderCore &shader, uint32_t textureSlot) const
    {
        const glm::vec3 shadowSun = glm::normalize(glm::vec3(m_ToSun.x, std::max(m_ToSun.y, MinimumSunHeight), m_ToSun.z));
        base::BindTexture(textureSlot, GL_TEXTURE_2D, m_ShadowReady ? m_ShadowTexture.GetRendererID() : 0);
        shader.SetUniform1i("u_CloudShadowMap", static_cast<int32_t>(textureSlot));
        shader.SetUniform1f("u_CloudShadowStrength", m_ShadowReady ? m_Settings.shadowStrength : 0.0f);
        shader.SetUniform1f("u_CloudShadowHalfSize", m_ShadowHalfSize);
        shader.SetUniform1f("u_CloudShadowPlaneHeight", m_Settings.bottom);
        shader.SetUniform1f("u_CloudShadowTop", m_Settings.top);
        shader.SetUniform3f("u_CloudShadowSunDirection", -shadowSun);
    }

    void CloudRenderer::Render(RendererViewport *viewport, const CloudLighting &lighting,
                               const std::function<void(base::ShaderCore &)> &applyAtmosphere)
    {
        if (!m_Settings.enabled || !m_Settings.visible || !m_TerrainTexture.IsValid() || !m_RenderShader || !m_CompositeShader || !EnsureNoise())
            return;

        TF3D_PROFILE_SCOPE_DOMAIN("renderer/clouds", PerformanceMonitor::Domain::Renderer);
        const FrameBuffer &frameBuffer = *viewport->GetFrameBuffer();
        const int32_t cloudWidth       = (frameBuffer.GetWidth() + 1) / 2;
        const int32_t cloudHeight      = (frameBuffer.GetHeight() + 1) / 2;
        m_CloudTexture.Allocate(cloudWidth, cloudHeight, 1, GL_RGBA16F, GL_NEAREST, GL_NEAREST);
        m_DistanceTexture.Allocate(cloudWidth, cloudHeight, 1, GL_R32F, GL_NEAREST, GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        const glm::mat4 inverseProjectionView = glm::inverse(viewport->GetCamera().GetProjectionViewMatrix());
        {
            TF3D_PROFILE_GPU_SCOPE("renderer/clouds/march");
            m_RenderShader->Bind();
            applyAtmosphere(*m_RenderShader);
            ApplyVolume(*m_RenderShader, 0);
            base::BindTexture(2, GL_TEXTURE_2D, frameBuffer.GetDepthTexture());
            base::BindTexture(3, GL_TEXTURE_CUBE_MAP, lighting.irradianceMap);
            m_RenderShader->SetUniform1i("u_SceneDepth", 2);
            m_RenderShader->SetUniform1i("u_IrradianceMap", 3);
            m_RenderShader->SetUniformMat4("u_InverseProjectionView", inverseProjectionView);
            m_RenderShader->SetUniform3f("u_CameraPosition", viewport->GetCamera().GetPosition());
            m_RenderShader->SetUniform3f("u_ToSun", lighting.toSun);
            m_RenderShader->SetUniform3f("u_SunIrradiance", lighting.sunIrradiance);
            m_RenderShader->SetUniform1f("u_SkyLightIntensity", lighting.skyLightIntensity);
            m_CloudTexture.BindImage(0, GL_WRITE_ONLY, GL_RGBA16F);
            m_DistanceTexture.BindImage(1, GL_WRITE_ONLY, GL_R32F);
            base::DispatchOver(cloudWidth, cloudHeight, 8);
        }
        {
            TF3D_PROFILE_GPU_SCOPE("renderer/clouds/composite");
            m_CompositeShader->Bind();
            base::BindTexture(0, GL_TEXTURE_3D, 0);
            m_CloudTexture.Bind(0);
            m_DistanceTexture.Bind(1);
            base::BindTexture(3, GL_TEXTURE_CUBE_MAP, 0);
            base::BindTexture(2, GL_TEXTURE_2D, frameBuffer.GetDepthTexture());
            m_CompositeShader->SetUniform1i("u_Clouds", 0);
            m_CompositeShader->SetUniform1i("u_CloudDistance", 1);
            m_CompositeShader->SetUniform1i("u_SceneDepth", 2);
            m_CompositeShader->SetUniformMat4("u_InverseProjectionView", inverseProjectionView);
            glBindImageTexture(0, frameBuffer.GetColorTexture(), 0, GL_FALSE, 0, GL_READ_WRITE, GL_RGBA16F);
            base::DispatchOver(frameBuffer.GetWidth(), frameBuffer.GetHeight(), 8);
            m_CompositeShader->Unbind();
        }
        for (uint32_t slot = 0; slot < 3; ++slot)
            base::BindTexture(slot, GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0);
    }
} // namespace tf3d::renderer
