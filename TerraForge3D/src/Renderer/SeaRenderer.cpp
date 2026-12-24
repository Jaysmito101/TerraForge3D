#include "Renderer/SeaRenderer.h"

#include "Base/GLUtils.h"
#include "Data/ApplicationState.h"
#include "Data/ResourceManager.h"
#include "Generators/GenerationManager.h"
#include "Generators/HeightfieldPyramid.h"
#include "Profiler.h"
#include "Renderer/RendererLights.h"
#include "Renderer/RendererSky.h"
#include "Utils/Utils.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/matrix_inverse.hpp>
#include <glm/gtc/type_ptr.hpp>

namespace tf3d::renderer
{
    namespace
    {
        constexpr int32_t WaveTextureSize     = 256;
        constexpr int32_t WaveTextureLevels   = 9;
        constexpr int32_t WaveWorkgroupSize   = 16;
        constexpr int32_t ShoreMapSize        = 1024;
        constexpr int32_t ShoreWorkgroupSize  = 16;
        constexpr int32_t ShadowMapSize       = 512;
        constexpr int32_t ShadowWorkgroupSize = 8;

        uint64_t HashValues(uint64_t revision, std::initializer_list<float> values)
        {
            uint64_t hash = 14695981039346656037ull;
            HashCombine64(hash, revision);
            for (float value : values)
                HashCombine64(hash, QuantizeFloatForHash(value));
            return hash;
        }
    } // namespace

    SeaRenderer::SeaRenderer(ApplicationState *appState)
    {
        m_AppState = appState;
        m_Inspector.LoadConfig(appState, "Sea");
        glGenVertexArrays(1, &m_Vao);
        ReloadShaders();
    }

    SeaRenderer::~SeaRenderer()
    {
        if (m_Vao != 0)
            glDeleteVertexArrays(1, &m_Vao);
    }

    float SeaRenderer::GetTerrainHeightOffset() const
    {
        const auto &fieldStatistics = m_AppState->generationManager->GetFieldStatisticsResult();
        const float fieldMinimum    = fieldStatistics.valid ? fieldStatistics.minimum : 0.0f;
        return -fieldMinimum + std::max(m_AppState->mainModel->planeSolidDepth, 0.0001f);
    }

    float SeaRenderer::GetSeaLevel() const
    {
        return m_Inspector.Root().Scope("WaterLevel").Get<float>("SeaLevel");
    }

    float SeaRenderer::GetWorldSeaLevel() const
    {
        return GetSeaLevel() + GetTerrainHeightOffset();
    }

    void SeaRenderer::UpdateWaves()
    {
        TF3D_PROFILE_GPU_SCOPE("renderer/sea/waves");
        if (!m_WaveTexture.IsValid()) {
            m_WaveTexture.Allocate(WaveTextureSize, WaveTextureSize, WaveTextureLevels, GL_RGBA16F,
                                   GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, GL_REPEAT, GL_REPEAT);
            m_WaveTexture.Bind(0);
            glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY, 8.0f);
        }
        m_WaveShader->Bind();
        m_WaveShader->SetUniform1f("u_Time", m_ElapsedTime * m_Inspector.Root().Scope("Waves").Get<float>("WaveSpeed", 0.3f));
        m_WaveTexture.BindImage(0, GL_WRITE_ONLY, GL_RGBA16F);
        base::DispatchOver(WaveTextureSize, WaveTextureSize, WaveWorkgroupSize);
        m_WaveTexture.Bind(0);
        glGenerateMipmap(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, 0);
        m_WaveShader->Unbind();
    }

    void SeaRenderer::UpdateShoreDistance(float terrainWorldSize)
    {
        const float seaLevel = GetSeaLevel();
        const uint64_t hash  = HashValues(m_AppState->generationManager->GetTerrainRevision(), {seaLevel, terrainWorldSize});
        if (m_ShoreTexture.IsValid() && hash == m_ShoreHash)
            return;

        TF3D_PROFILE_GPU_SCOPE("renderer/sea/shore-distance");
        m_ShoreTexture.Allocate(ShoreMapSize, ShoreMapSize, 1, GL_R16F, GL_LINEAR, GL_LINEAR);
        for (auto &texture : m_FloodTexture)
            texture.Allocate(ShoreMapSize, ShoreMapSize, 1, GL_RG32F, GL_NEAREST, GL_NEAREST);
        m_ShoreShader->Bind();
        base::BindTexture(0, GL_TEXTURE_2D, m_AppState->generationManager->GetHeightPyramid()->GetRendererID());
        m_ShoreShader->SetUniform1i("u_HeightPyramid", 0);
        m_ShoreShader->SetUniform1f("u_SeaLevel", seaLevel);
        m_ShoreShader->SetUniform1f("u_TerrainWorldSize", terrainWorldSize);
        m_ShoreTexture.BindImage(2, GL_WRITE_ONLY, GL_R16F);

        int32_t target   = 0;
        const auto flood = [&](int32_t pass, int32_t jump) {
            m_FloodTexture[1 - target].BindImage(0, GL_READ_ONLY, GL_RG32F);
            m_FloodTexture[target].BindImage(1, GL_WRITE_ONLY, GL_RG32F);
            m_ShoreShader->SetUniform1i("u_Pass", pass);
            m_ShoreShader->SetUniform1i("u_Jump", jump);
            base::DispatchOver(ShoreMapSize, ShoreMapSize, ShoreWorkgroupSize);
            target = 1 - target;
        };
        flood(0, 0);
        for (int32_t jump = ShoreMapSize / 2; jump > 0; jump /= 2)
            flood(1, jump);
        flood(2, 0);
        m_ShoreShader->Unbind();
        glBindTexture(GL_TEXTURE_2D, 0);
        m_ShoreHash = hash;
    }

    void SeaRenderer::UpdateShadow(float terrainWorldSize)
    {
        const auto *lights    = m_AppState->rendererManager->GetRendererLights();
        const glm::vec3 toSun = -glm::normalize(lights->GetSunDirection());
        const float seaLevel  = GetSeaLevel();
        const float sunRadius = lights->GetSunAngularRadius();
        const auto *pyramid   = m_AppState->generationManager->GetHeightPyramid();
        const uint64_t hash   = HashValues(m_AppState->generationManager->GetTerrainRevision(),
                                           {seaLevel, terrainWorldSize, toSun.x, toSun.y, toSun.z, sunRadius});
        if (m_ShadowTexture.IsValid() && hash == m_ShadowHash)
            return;

        TF3D_PROFILE_GPU_SCOPE("renderer/sea/shadow");
        m_ShadowTexture.Allocate(ShadowMapSize, ShadowMapSize, 1, GL_R8, GL_LINEAR, GL_LINEAR);
        m_ShadowShader->Bind();
        base::BindTexture(0, GL_TEXTURE_2D, pyramid->GetRendererID());
        m_ShadowShader->SetUniform1i("u_HeightPyramid", 0);
        m_ShadowShader->SetUniform1i("u_PyramidLevels", pyramid->GetMipLevels());
        m_ShadowShader->SetUniform1f("u_SeaLevel", seaLevel);
        m_ShadowShader->SetUniform1f("u_TerrainWorldSize", terrainWorldSize);
        m_ShadowShader->SetUniform3f("u_ToSun", toSun);
        m_ShadowShader->SetUniform1f("u_SunAngularRadius", sunRadius);
        m_ShadowTexture.BindImage(0, GL_WRITE_ONLY, GL_R8);
        base::DispatchOver(ShadowMapSize, ShadowMapSize, ShadowWorkgroupSize);
        m_ShadowShader->Unbind();
        glBindTexture(GL_TEXTURE_2D, 0);
        m_ShadowHash = hash;
    }

    void SeaRenderer::BindUniforms(RendererViewport *viewport, float terrainWorldSize)
    {
        const glm::mat4 &projectionView = viewport->GetCamera().GetProjectionViewMatrix();
        m_Shader->SetUniformMat4("u_ProjectionView", projectionView);
        m_Shader->SetUniformMat4("u_InverseProjectionView", glm::inverse(projectionView));
        m_Shader->SetUniform3f("u_CameraPosition", viewport->GetCamera().GetPosition());
        m_Shader->SetUniform2f("u_ViewportResolution", static_cast<float>(viewport->GetWidth()),
                               static_cast<float>(viewport->GetHeight()));
        m_Shader->SetUniform2f("u_TerrainMinimumXZ", glm::vec2(-terrainWorldSize * 0.5f));
        m_Shader->SetUniform2f("u_TerrainWorldSize", terrainWorldSize, terrainWorldSize);
        m_Shader->SetUniform1f("u_SeaWorldHeight", GetWorldSeaLevel());
        m_Shader->SetUniform1f("u_TerrainHeightOffset", GetTerrainHeightOffset());
        m_Shader->SetUniform3f("u_TerrainAlbedo", m_AppState->rendererManager->GetTerrainMaterial().albedo);
        m_Shader->SetUniform1f("u_Time", m_ElapsedTime);

        m_Inspector.ApplyToShader(*m_Shader);

        const auto *heightPyramid = m_AppState->generationManager->GetHeightPyramid();
        m_Shader->SetUniform1i("u_HeightPyramid", 5);
        m_Shader->SetUniform1i("u_PyramidLevels",
                               heightPyramid != nullptr ? heightPyramid->GetMipLevels() : 1);
        m_Shader->SetUniform1i("u_SceneColor", 6);
        m_Shader->SetUniform1i("u_SceneDepth", 7);

        auto *rendererLights = m_AppState->rendererManager->GetRendererLights();
        auto *skyRenderer    = m_AppState->rendererManager->GetSkyRenderer();
        const bool skyReady  = rendererLights != nullptr && skyRenderer != nullptr &&
                              rendererLights->IsSkyLightEnabled() && skyRenderer->IsSkyReady();
        m_Shader->SetUniform1i("u_EnableSkyLight", skyReady ? 1 : 0);
        m_Shader->SetUniform1f("u_SkyLightIntensity",
                               rendererLights != nullptr ? rendererLights->GetSkyLightIntensity() : 0.0f);
        m_Shader->SetUniform3f("u_SunDirection",
                               rendererLights != nullptr ? rendererLights->GetSunDirection() : glm::vec3(0.0f));
        m_Shader->SetUniform3f("u_SunColor",
                               rendererLights != nullptr ? rendererLights->GetSunColor() : glm::vec3(0.0f));
        m_Shader->SetUniform1f("u_SunIntensity",
                               rendererLights != nullptr ? rendererLights->GetSunIntensity() : 0.0f);
        m_Shader->SetUniform1f("u_SunAngularRadius", rendererLights != nullptr ? rendererLights->GetSunAngularRadius() : 0.0f);
        m_Shader->SetUniform1i("u_Waves", 0);
        m_Shader->SetUniform1i("u_IrradianceMap", 1);
        m_Shader->SetUniform1i("u_SpecularMap", 2);
        auto *selfShadow         = m_AppState->rendererManager->GetTerrainSelfShadow();
        const bool hasSelfShadow = selfShadow != nullptr && selfShadow->IsReady();
        if (hasSelfShadow)
            selfShadow->Bind(8);
        m_Shader->SetUniform1i("u_TerrainSelfShadow", 8);
        m_Shader->SetUniform1i("u_SeaShadow", 9);
        m_Shader->SetUniform1i("u_ShoreDistance", 10);
        m_Shader->SetUniform1i("u_HasTerrainSelfShadow", hasSelfShadow ? 1 : 0);
        if (skyRenderer != nullptr)
            skyRenderer->ApplyAtmosphere(*m_Shader, 11);
    }

    void SeaRenderer::CopyScene(const FrameBuffer &frameBuffer)
    {
        TF3D_PROFILE_GPU_SCOPE("renderer/sea/copy-scene");
        const int32_t width  = frameBuffer.GetWidth();
        const int32_t height = frameBuffer.GetHeight();
        m_SceneColor.Allocate(width, height, 1, GL_RGBA16F, GL_LINEAR, GL_LINEAR);
        m_SceneDepth.Allocate(width, height, 1, GL_DEPTH_COMPONENT24, GL_NEAREST, GL_NEAREST);
        glCopyImageSubData(frameBuffer.GetColorTexture(), GL_TEXTURE_2D, 0, 0, 0, 0,
                           m_SceneColor.GetRendererID(), GL_TEXTURE_2D, 0, 0, 0, 0, width, height, 1);
        glCopyImageSubData(frameBuffer.GetDepthTexture(), GL_TEXTURE_2D, 0, 0, 0, 0,
                           m_SceneDepth.GetRendererID(), GL_TEXTURE_2D, 0, 0, 0, 0, width, height, 1);
    }

    void SeaRenderer::Render(RendererViewport *viewport)
    {
        TF3D_PROFILE_SCOPE_DOMAIN("renderer/sea/draw", PerformanceMonitor::Domain::Renderer);
        if (!IsEnabled() || viewport == nullptr || !m_Shader || !m_WaveShader ||
            !m_ShoreShader || !m_ShadowShader ||
            m_AppState == nullptr || m_AppState->generationManager == nullptr ||
            m_AppState->mainModel == nullptr || !m_AppState->mainModel->isGeneratedPlane ||
            m_AppState->generationManager->GetHeightPyramid() == nullptr ||
            !m_AppState->generationManager->GetHeightPyramid()->IsReady()) {
            return;
        }

        const float terrainWorldSize = std::max(std::abs(m_AppState->mainMap.tileSize) * 2.0f, 0.0001f);
        m_ElapsedTime                = static_cast<float>(glfwGetTime());
        UpdateWaves();
        UpdateShoreDistance(terrainWorldSize);
        UpdateShadow(terrainWorldSize);

        CopyScene(*viewport->GetFrameBuffer());
        viewport->GetFrameBuffer()->Begin();
        // The shader writes the depth of the water, which clouds need later.
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        glDepthMask(GL_TRUE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glBlendEquation(GL_FUNC_ADD);

        m_Shader->Bind();
        BindUniforms(viewport, terrainWorldSize);

        const auto *heightPyramid = m_AppState->generationManager->GetHeightPyramid();
        base::BindTexture(5, GL_TEXTURE_2D, heightPyramid->GetRendererID());
        m_SceneColor.Bind(6);
        m_SceneDepth.Bind(7);

        auto *skyRenderer   = m_AppState->rendererManager->GetSkyRenderer();
        const bool skyReady = skyRenderer != nullptr && skyRenderer->IsSkyReady();
        m_ShadowTexture.Bind(9);
        m_ShoreTexture.Bind(10);
        m_WaveTexture.Bind(0);
        base::BindTexture(1, GL_TEXTURE_CUBE_MAP, skyReady ? skyRenderer->GetIrradianceMap() : 0);
        base::BindTexture(2, GL_TEXTURE_CUBE_MAP, skyReady ? skyRenderer->GetSpecularMap() : 0);

        {
            TF3D_PROFILE_GPU_SCOPE("renderer/sea/draw/gpu");
            glBindVertexArray(m_Vao);
            glDrawArrays(GL_TRIANGLES, 0, 3);
            TF3D_PROFILE_COUNTER_DOMAIN("gpu/draw-calls", 1.0, PerformanceMonitor::Domain::Gpu);
        }
        glBindVertexArray(0);

        m_Shader->Unbind();
        glDepthMask(GL_TRUE);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDisable(GL_BLEND);
    }

    void SeaRenderer::ShowSettings()
    {
        m_Inspector.Render();
        if (m_Inspector.GetLastAction() == "ReloadSeaShaders")
            ReloadShaders();
    }

    void SeaRenderer::ReloadShaders()
    {
        if (m_AppState != nullptr && m_AppState->resourceManager != nullptr) {
            m_Shader       = m_AppState->resourceManager->LoadGraphicsShader("sea", true);
            m_WaveShader   = m_AppState->resourceManager->LoadComputeShader("sea/waves/compute", true);
            m_ShoreShader  = m_AppState->resourceManager->LoadComputeShader("sea/shore/compute", true);
            m_ShadowShader = m_AppState->resourceManager->LoadComputeShader("sea/shadow/compute", true);
            m_ShoreHash    = 0;
            m_ShadowHash   = 0;
        }
    }
} // namespace tf3d::renderer
