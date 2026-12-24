#include "Renderer/ObjectRenderer.h"

#include "Base/GLUtils.h"
#include "Data/ApplicationState.h"
#include "Profiler.h"
#include "Utils/Utils.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_inverse.hpp>
#include <glm/gtc/type_ptr.hpp>

namespace tf3d::renderer
{

    ObjectRenderer::ObjectRenderer(ApplicationState *appState)
    {
        m_AppState = appState;
        glGenVertexArrays(1, &m_PostProcessVao);
        ReloadShaders();
    }

    ObjectRenderer::~ObjectRenderer()
    {
        if (m_PostProcessVao != 0)
            glDeleteVertexArrays(1, &m_PostProcessVao);
    }

    void ObjectRenderer::Render(RendererViewport *viewport)
    {
        TF3D_PROFILE_SCOPE_DOMAIN("renderer/object", PerformanceMonitor::Domain::Renderer);
        TF3D_PROFILE_BEGIN(objectSetupProfile, "renderer/object/setup");
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_TRUE);
        glDepthRange(0.0f, 1.0f);
        m_Shader->Bind();
        m_AppState->generationManager->GetHeightmapData()->Bind(0);
        auto *slopeTexture         = m_AppState->generationManager->GetSlopeTexture();
        const bool hasSlopeTexture = m_AppState->generationManager->HasSlopeTexture();
        if (slopeTexture && hasSlopeTexture) {
            slopeTexture->Bind(5);
        } else {
            base::BindTexture(5, GL_TEXTURE_2D, 0);
        }
        auto *terrainSelfShadow         = m_AppState->rendererManager->GetTerrainSelfShadow();
        const bool hasTerrainSelfShadow = terrainSelfShadow != nullptr && terrainSelfShadow->IsReady();
        if (hasTerrainSelfShadow) {
            terrainSelfShadow->Bind(6);
        } else {
            base::BindTexture(6, GL_TEXTURE_2D, 0);
        }
        m_Shader->SetUniform1i("u_TerrainSelfShadow", 6);
        m_Shader->SetUniform1i("u_HasTerrainSelfShadow", hasTerrainSelfShadow ? 1 : 0);
        auto *heightfieldAmbient         = m_AppState->rendererManager->GetHeightfieldAmbientCache();
        const bool hasHeightfieldAmbient = heightfieldAmbient != nullptr && heightfieldAmbient->IsReady();
        if (hasHeightfieldAmbient) {
            heightfieldAmbient->Bind(8);
        } else {
            base::BindTexture(8, GL_TEXTURE_2D, 0);
        }
        m_Shader->SetUniform1i("u_TerrainAmbient", 8);
        m_Shader->SetUniform1i("u_HasTerrainAmbient", hasHeightfieldAmbient ? 1 : 0);
        auto *heightfieldGI         = m_AppState->rendererManager->GetHeightfieldGICache();
        const bool hasHeightfieldGI = heightfieldGI != nullptr && heightfieldGI->IsReady();
        if (hasHeightfieldGI) {
            heightfieldGI->Bind(9);
        } else {
            base::BindTexture(9, GL_TEXTURE_2D, 0);
        }
        m_Shader->SetUniform1i("u_TerrainGI", 9);
        m_Shader->SetUniform1i("u_HasTerrainGI", hasHeightfieldGI ? 1 : 0);
        auto *manager        = m_AppState->rendererManager;
        auto *terrainCavity  = manager->GetTerrainCavityCache();
        const auto material  = manager->GetTerrainMaterial();
        const bool hasCavity = material.cavityEnabled && terrainCavity != nullptr && terrainCavity->IsReady();
        if (hasCavity) {
            terrainCavity->Bind(10);
        } else {
            base::BindTexture(10, GL_TEXTURE_2D, 0);
        }
        m_Shader->SetUniform1i("u_TerrainCavity", 10);
        m_Shader->SetUniform1i("u_HasTerrainCavity", hasCavity ? 1 : 0);
        m_Shader->SetUniform1f("u_CreaseDarkening", material.creaseDarkening);
        m_Shader->SetUniform1f("u_RidgeBrightening", material.ridgeBrightening);
        m_Shader->SetUniform3f("u_MaterialAlbedo", material.albedo);
        m_Shader->SetUniform3f("u_SideAlbedo", material.sideAlbedo);
        m_Shader->SetUniform1f("u_MaterialRoughness", material.roughness);
        m_Shader->SetUniform1f("u_MaterialSpecular", material.specular);
        m_Shader->SetUniform1f("u_Exposure", manager->GetPostProcessor()->GetExposure());
        manager->GetSkyRenderer()->ApplyAtmosphere(*m_Shader, 11);
        m_Shader->SetUniform1i("u_SlopeTexture", 5);
        m_Shader->SetUniform1i("u_HasSlopeTexture", hasSlopeTexture ? 1 : 0);
        m_Shader->SetUniformMat4("u_ProjectionView", viewport->GetCamera().GetProjectionViewMatrix());
        m_Shader->SetUniform3f("u_CameraPosition", viewport->GetCamera().GetPosition());
        m_Shader->SetUniform1i("u_Resolution", m_AppState->mainMap.tileResolution);
        m_Shader->SetUniform1i("u_InvertNormals", m_InvertNormals);
        m_Shader->SetUniform1i("u_ViewNormals", m_ViewNormals ? 1 : 0);
        m_Shader->SetUniform1i("u_ViewSlope", m_ViewSlope ? 1 : 0);
        m_Shader->SetUniform1i("u_ViewTerrainSelfShadow", m_ViewTerrainSelfShadow ? 1 : 0);
        m_Shader->SetUniform1i("u_ViewTerrainAmbient", m_ViewTerrainAmbient ? 1 : 0);
        m_Shader->SetUniform1i("u_ViewTerrainBentNormal", m_ViewTerrainBentNormal ? 1 : 0);
        m_Shader->SetUniform1i("u_ViewTerrainCavity", m_ViewTerrainCavity ? 1 : 0);
        m_Shader->SetUniform1f("u_TileSize", m_AppState->mainMap.tileSize);
        m_Shader->SetUniform2f("u_TileOffset", m_AppState->mainMap.tileOffsetX,
                               m_AppState->mainMap.tileOffsetY);
        const bool isPlane          = m_AppState->mainModel != nullptr && m_AppState->mainModel->isGeneratedPlane;
        const auto &fieldStatistics = m_AppState->generationManager->GetFieldStatisticsResult();
        const float fieldMinimum    = fieldStatistics.valid ? fieldStatistics.minimum : 0.0f;
        const float solidDepth      = isPlane ? std::max(m_AppState->mainModel->planeSolidDepth, 0.0001f) : 0.0f;
        m_Shader->SetUniform1i("u_PlaneMode", isPlane ? 1 : 0);
        m_Shader->SetUniform1f("u_FieldMinimum", fieldMinimum);
        m_Shader->SetUniform1f("u_HeightOffset", isPlane ? -fieldMinimum + solidDepth : 0.0f);
        m_Shader->SetUniform1f("u_SolidDepth", solidDepth);
        const auto *sea   = manager->GetSeaRenderer();
        const bool hasSea = isPlane && sea != nullptr && sea->IsEnabled();
        m_Shader->SetUniform1i("u_HasSea", hasSea ? 1 : 0);
        m_Shader->SetUniform1f("u_SeaWorldHeight", hasSea ? sea->GetWorldSeaLevel() : 0.0f);
        TF3D_PROFILE_END(objectSetupProfile);
        {
            TF3D_PROFILE_SCOPE_DOMAIN("renderer/object/post-process", PerformanceMonitor::Domain::Renderer);
            if (isPlane && m_PostProcessShader && viewport->GetCamera().GetPosition().y > 0.0f) {
                m_PostProcessShader->Bind();
                const glm::mat4 inverseProjectionView = glm::inverse(viewport->GetCamera().GetProjectionViewMatrix());
                m_PostProcessShader->SetUniformMat4("u_InverseProjectionView", inverseProjectionView);
                m_PostProcessShader->SetUniformMat4("u_ProjectionView", viewport->GetCamera().GetProjectionViewMatrix());
                m_PostProcessShader->SetUniform3f("u_CameraPosition", viewport->GetCamera().GetPosition());
                m_PostProcessShader->SetUniform2f("u_ViewportResolution", viewport->GetWidth(), viewport->GetHeight());
                m_PostProcessShader->SetUniform3f("u_Color", 0.25f, 0.27f, 0.30f);
                auto *rendererLights      = m_AppState->rendererManager->GetRendererLights();
                auto *skyRenderer         = m_AppState->rendererManager->GetSkyRenderer();
                const bool enableSkyLight = rendererLights->IsSkyLightEnabled() && skyRenderer->IsSkyReady();
                m_PostProcessShader->SetUniform1i("u_EnableSkyLight", enableSkyLight ? 1 : 0);
                m_PostProcessShader->SetUniform1f("u_SkyLightIntensity", rendererLights->GetSkyLightIntensity());
                m_PostProcessShader->SetUniform3f("u_SunDirection", rendererLights->GetSunDirection());
                m_PostProcessShader->SetUniform3f("u_SunColor", rendererLights->GetSunColor());
                m_PostProcessShader->SetUniform1f("u_SunIntensity", rendererLights->GetSunIntensity());
                m_PostProcessShader->SetUniform1f("u_BlockHalfExtent", std::abs(m_AppState->mainMap.tileSize));
                const float edgeHeight = fieldStatistics.valid
                                             ? std::max(fieldStatistics.percentiles[fieldStatistics.percentiles.size() / 2] - fieldMinimum, 0.0f)
                                             : 0.0f;
                m_PostProcessShader->SetUniform1f("u_BlockHeight", solidDepth + edgeHeight);
                m_PostProcessShader->SetUniform1i("u_DisplayReferred", IsDataViewActive() ? 1 : 0);
                manager->GetPostProcessor()->ApplyToneMapping(*m_PostProcessShader);
                skyRenderer->ApplyAtmosphere(*m_PostProcessShader, 11);

                base::BindTexture(1, GL_TEXTURE_CUBE_MAP, enableSkyLight ? skyRenderer->GetIrradianceMap() : 0);
                m_PostProcessShader->SetUniform1i("u_IrradianceMap", 1);
                auto *planarShadowCache    = m_AppState->rendererManager->GetPlanarShadowCache();
                const bool hasPlanarShadow = planarShadowCache != nullptr && planarShadowCache->IsReady();
                if (hasPlanarShadow) {
                    planarShadowCache->Bind(7);
                } else {
                    base::BindTexture(7, GL_TEXTURE_2D, 0);
                }
                m_PostProcessShader->SetUniform1i("u_TerrainPlanarShadow", 7);
                m_PostProcessShader->SetUniform1i("u_HasTerrainPlanarShadow", hasPlanarShadow ? 1 : 0);
                m_PostProcessShader->SetUniform1f("u_PlanarShadowSoftness",
                                                  m_AppState->rendererManager->GetPlanarShadowSoftness());
                if (hasPlanarShadow) {
                    const auto atlasMinimum   = planarShadowCache->GetAtlasMinimumXZ();
                    const auto atlasWorldSize = planarShadowCache->GetAtlasWorldSize();
                    m_PostProcessShader->SetUniform2f("u_PlanarShadowMinimumXZ", atlasMinimum);
                    m_PostProcessShader->SetUniform2f("u_PlanarShadowWorldSize", atlasWorldSize);
                }
                {
                    TF3D_PROFILE_GPU_SCOPE("renderer/object/post-process/gpu");
                    glBindVertexArray(m_PostProcessVao);
                    glDrawArrays(GL_TRIANGLES, 0, 3);
                    TF3D_PROFILE_COUNTER_DOMAIN("gpu/draw-calls", 1.0, PerformanceMonitor::Domain::Gpu);
                }
                glBindVertexArray(0);

                m_Shader->Bind();
            }
        }

        TF3D_PROFILE_BEGIN(objectMaterialStateProfile, "renderer/object/material-state");
        m_Shader->SetUniform1i("u_RequiresDrawBrush", m_DrawBrushSettings && m_DrawBrushSettings->m_ShowBrushCursor && viewport->IsHovered());
        m_Shader->SetUniform1i("u_DrawMask", m_DrawBrushSettings && m_DrawBrushSettings->m_ShowMask && m_DrawBrushSettings->m_MaskTexture != -1);
        m_Shader->SetUniform1i("u_SignedMask", m_DrawBrushSettings && m_DrawBrushSettings->m_SignedMask ? 1 : 0);
        if (m_DrawBrushSettings) {
            m_Shader->SetUniform4f("u_BrushSettings0", m_DrawBrushSettings->m_BrushPositionX,
                                   m_DrawBrushSettings->m_BrushPositionY,
                                   m_DrawBrushSettings->m_BrushSize,
                                   m_DrawBrushSettings->m_BrushFalloff);
            m_Shader->SetUniform3f("u_MaskColor", m_DrawBrushSettings->m_MaskColor);
            m_Shader->SetUniform1i("u_InvertMask", m_DrawBrushSettings->m_InvertMask ? 1 : 0);

            if (m_DrawBrushSettings->m_MaskTexture != -1) {
                base::BindTexture(4, GL_TEXTURE_2D, m_DrawBrushSettings->m_MaskTexture);
                m_Shader->SetUniform1i("u_MaskTexture", 4);
            }
        }

        auto *rendererLights = m_AppState->rendererManager->GetRendererLights();
        m_Shader->SetUniform3f("u_SunDirection", rendererLights->GetSunDirection());
        m_Shader->SetUniform3f("u_SunColor", rendererLights->GetSunColor());
        m_Shader->SetUniform1f("u_SunIntensity", rendererLights->GetSunIntensity());
        m_Shader->SetUniform1i("u_EnableSkyLight",
                               (rendererLights->IsSkyLightEnabled() &&
                                m_AppState->rendererManager->GetSkyRenderer()->IsSkyReady())
                                   ? 1
                                   : 0);
        m_Shader->SetUniform1f("u_SkyLightIntensity",
                               rendererLights->GetSkyLightIntensity());

        base::BindTexture(1, GL_TEXTURE_CUBE_MAP, m_AppState->rendererManager->GetSkyRenderer()->IsSkyReady() ? m_AppState->rendererManager->GetSkyRenderer()->GetIrradianceMap() : 0);
        m_Shader->SetUniform1i("u_IrradianceMap", 1);
        base::BindTexture(2, GL_TEXTURE_CUBE_MAP, m_AppState->rendererManager->GetSkyRenderer()->IsSkyReady() ? m_AppState->rendererManager->GetSkyRenderer()->GetSpecularMap() : 0);
        m_Shader->SetUniform1i("u_SpecularMap", 2);
        base::BindTexture(3, GL_TEXTURE_2D, m_AppState->rendererManager->GetSkyRenderer()->IsSkyReady() ? m_AppState->rendererManager->GetSkyRenderer()->GetBrdfLut() : 0);
        m_Shader->SetUniform1i("u_BrdfLut", 3);
        TF3D_PROFILE_END(objectMaterialStateProfile);

        {
            TF3D_PROFILE_SCOPE_DOMAIN("renderer/object/terrain-draw", PerformanceMonitor::Domain::Renderer);
            TF3D_PROFILE_GPU_SCOPE("renderer/object/terrain-draw/gpu");
            m_AppState->mainModel->Render();
            TF3D_PROFILE_COUNTER_DOMAIN("gpu/draw-calls", 1.0, PerformanceMonitor::Domain::Gpu);
        }

        // m_CustomBaseShapeDrawSettings = nullptr;
    }

    void ObjectRenderer::ShowSettings()
    {
        ImGui::Checkbox("Invert Normals", &m_InvertNormals);
        if (ImGui::Checkbox("View Normals", &m_ViewNormals) && m_ViewNormals)
            m_ViewSlope = false;
        if (ImGui::Checkbox("View Slope", &m_ViewSlope) && m_ViewSlope)
            m_ViewNormals = false;
        ImGui::Checkbox("View Terrain Self Shadow", &m_ViewTerrainSelfShadow);
        ImGui::Checkbox("View Terrain Ambient", &m_ViewTerrainAmbient);
        ImGui::Checkbox("View Terrain Bent Normal", &m_ViewTerrainBentNormal);
        ImGui::Checkbox("View Terrain Cavity", &m_ViewTerrainCavity);
        if (ImGui::Button("Reload Shaders"))
            ReloadShaders();
    }

    void ObjectRenderer::ReloadShaders()
    {
        m_Shader            = m_AppState->resourceManager->LoadGraphicsShader("object_mode", true);
        m_PostProcessShader = m_AppState->resourceManager->LoadGraphicsShader("post_process/base_surface", true);
    }
} // namespace tf3d::renderer
