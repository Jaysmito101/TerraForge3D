#include "Renderer/RendererManager.h"
#include "Data/ApplicationState.h"
#include "Generators/HeightfieldPyramid.h"
#include "Profiler.h"
#include "Utils/JsonIncludeResolver.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>

namespace tf3d::renderer
{
    namespace
    {
        nlohmann::json::json_pointer SettingPointer(std::string name)
        {
            std::replace(name.begin(), name.end(), '.', '/');
            return nlohmann::json::json_pointer("/" + name);
        }

        nlohmann::json ExpandVector(const nlohmann::json &value)
        {
            constexpr std::array<const char *, 4> components = {"X", "Y", "Z", "W"};
            if (!value.is_array() || value.size() > components.size())
                return value;
            nlohmann::json vector = nlohmann::json::object();
            for (size_t index = 0; index < value.size(); ++index)
                vector[components[index]] = value[index];
            return vector;
        }

        bool HasSettings(const nlohmann::json &settings, const nlohmann::json &expected)
        {
            if (expected.is_object()) {
                return std::all_of(expected.items().begin(), expected.items().end(), [&settings](const auto &item) {
                    return settings.contains(item.key()) && HasSettings(settings[item.key()], item.value());
                });
            }
            if (expected.is_number() && settings.is_number())
                return std::abs(settings.get<double>() - expected.get<double>()) < 1e-4;
            return settings == expected;
        }
    } // namespace

    RendererManager::RendererManager(ApplicationState *appState)
    {
        m_AppState = appState;
        m_TerrainInspector.LoadConfig(appState, "Terrain");
        m_ObjectRenderer      = std::make_shared<ObjectRenderer>(appState);
        m_HeightmapRenderer   = std::make_shared<HeightmapRenderer>(appState);
        m_TextureSlotRenderer = std::make_shared<TextureSlotRenderer>(appState);
        m_WireframeRenderer   = std::make_shared<WireframeRenderer>(appState);

        m_RendererLights          = std::make_shared<RendererLights>(appState);
        m_RendererSky             = std::make_shared<RendererSky>(appState);
        m_TerrainSelfShadow       = std::make_shared<TerrainSelfShadow>(appState);
        m_PlanarShadowCache       = std::make_shared<PlanarShadowCache>(appState);
        m_HeightfieldAmbientCache = std::make_shared<HeightfieldAmbientCache>(appState);
        m_HeightfieldGICache      = std::make_shared<HeightfieldGICache>(appState);
        m_TerrainCavityCache      = std::make_shared<TerrainCavityCache>(appState);
        m_SeaRenderer             = std::make_shared<SeaRenderer>(appState);
        m_PostProcessor           = std::make_shared<PostProcessor>(appState);
        LoadLooks();
    }

    void RendererManager::LoadLooks()
    {
        utils::JsonIncludeResolverOptions resolverOptions;
        resolverOptions.rootDirectory  = std::filesystem::path(m_AppState->constants.dataDir) / "inspectors";
        resolverOptions.pathMode       = utils::JsonIncludePathMode::RelativeToIncludingFile;
        resolverOptions.restrictToRoot = true;

        const auto path = resolverOptions.rootDirectory / "Looks" / "Presets.json";
        std::string error;
        const auto looks = utils::JsonIncludeResolver(resolverOptions).ResolveFile(path, &error);
        if (!looks || !looks->is_array()) {
            TF3D_LOG_ERROR("Could not read the renderer looks from '{}': {}", path.string(), error);
            return;
        }

        const nlohmann::json settings = GetLookSettings();
        for (const auto &entry : *looks) {
            if (!entry.is_object() || !entry.contains("Name") || !entry["Name"].is_string() ||
                !entry.contains("Values") || !entry["Values"].is_object()) {
                TF3D_LOG_ERROR("Skipped a renderer look without a name or values in '{}'", path.string());
                continue;
            }
            inspector::InspectorPreset look;
            look.name        = entry["Name"].get<std::string>();
            look.label       = entry.value("Label", look.name);
            look.description = entry.value("Description", "");
            for (const auto &[name, value] : entry["Values"].items()) {
                const auto pointer = SettingPointer(name);
                if (!settings.contains(pointer)) {
                    TF3D_LOG_WARN("Renderer look '{}' ignores the unknown setting '{}'", look.name, name);
                    continue;
                }
                look.values[pointer] = ExpandVector(value);
            }
            m_Looks.push_back(std::move(look));
        }
    }

    nlohmann::json RendererManager::GetLookSettings() const
    {
        return {{"Terrain", SaveTerrainSettings()->ToJson()},
                {"Lights", m_RendererLights->Save()->ToJson()},
                {"Sky", m_RendererSky->Save()->ToJson()},
                {"Image", m_PostProcessor->Save()->ToJson()}};
    }

    const inspector::InspectorPreset *RendererManager::GetActiveLook() const
    {
        const nlohmann::json settings = GetLookSettings();
        const auto look               = std::find_if(m_Looks.begin(), m_Looks.end(), [&settings](const inspector::InspectorPreset &candidate) {
            return !candidate.values.empty() && HasSettings(settings, candidate.values);
        });
        return look != m_Looks.end() ? &*look : nullptr;
    }

    bool RendererManager::ApplyLook(const std::string &name)
    {
        const auto look = std::find_if(m_Looks.begin(), m_Looks.end(),
                                       [&name](const inspector::InspectorPreset &candidate) { return candidate.name == name; });
        if (look == m_Looks.end())
            return false;

        const auto apply = [&look](const char *group, const exporters::SerializerNode &state, const auto &load) {
            if (!look->values.contains(group))
                return true;
            state->Merge(*exporters::CreateSerializerNodeFromJson(look->values[group]));
            if (load(state))
                return true;
            TF3D_LOG_ERROR("The '{}' settings of renderer look '{}' were rejected", group, look->name);
            return false;
        };
        bool applied = apply("Terrain", SaveTerrainSettings(), [this](const auto &state) { return LoadTerrainSettings(state); });
        applied &= apply("Lights", m_RendererLights->Save(), [this](const auto &state) { return m_RendererLights->Load(state); });
        applied &= apply("Sky", m_RendererSky->Save(), [this](const auto &state) { return m_RendererSky->Load(state); });
        applied &= apply("Image", m_PostProcessor->Save(), [this](const auto &state) { return m_PostProcessor->Load(state); });
        return applied;
    }

    void RendererManager::ShowLooks()
    {
        if (m_Looks.empty())
            return;

        constexpr double matchInterval = 0.25;
        if (ImGui::GetTime() >= m_NextLookMatchTime) {
            m_ShownLook         = GetActiveLook();
            m_NextLookMatchTime = ImGui::GetTime() + matchInterval;
        }

        const inspector::InspectorPreset *active = m_ShownLook;
        if (ImGui::BeginCombo("Look", active != nullptr ? active->label.c_str() : "Custom")) {
            for (const inspector::InspectorPreset &look : m_Looks) {
                const bool selected = &look == active;
                if (ImGui::Selectable((look.label + "##" + look.name).c_str(), selected)) {
                    ApplyLook(look.name);
                    m_NextLookMatchTime = 0.0;
                }
                inspector::RenderInspectorTooltip(look.label, look.description);
                if (selected)
                    ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        inspector::RenderInspectorTooltip("Look", active != nullptr
                                                      ? active->description
                                                      : "Choose a look for the terrain material, lights, sky, and image.");
        ImGui::Separator();
    }

    RendererManager::~RendererManager()
    {
    }

    bool RendererManager::IsWindowVisible() const
    {
        return m_AppState != nullptr && m_AppState->windows.rendererSettings;
    }

    bool *RendererManager::IsWindowVisiblePtr()
    {
        return m_AppState != nullptr ? &m_AppState->windows.rendererSettings : nullptr;
    }

    void RendererManager::Update()
    {
        TF3D_PROFILE_SCOPE_DOMAIN("renderer/lighting-caches", PerformanceMonitor::Domain::Renderer);
        m_RendererSky->Update(*m_RendererLights);
        UpdateTerrainSelfShadowCache();
        UpdatePlanarShadowCache();
        UpdateTerrainCavityCache();
        UpdateHeightfieldAmbientCache();
        UpdateHeightfieldGICache();
    }

    void RendererManager::UpdateTerrainSelfShadowCache()
    {
        TF3D_PROFILE_SCOPE_DOMAIN("renderer/cache/terrain-self-shadow", PerformanceMonitor::Domain::Renderer);
        if (m_TerrainSelfShadow == nullptr || m_AppState == nullptr ||
            m_AppState->generationManager == nullptr || m_RendererLights == nullptr) {
            return;
        }

        m_TerrainSelfShadow->Update(
            m_AppState->generationManager->GetHeightmapData(),
            m_AppState->generationManager->GetHeightPyramid(),
            m_AppState->generationManager->GetTerrainRevision(),
            m_RendererLights->GetSunDirection(),
            m_RendererLights->GetSunAngularRadius(),
            std::max(std::abs(m_AppState->mainMap.tileSize) * 2.0f, 0.0001f));
    }

    void RendererManager::UpdatePlanarShadowCache()
    {
        TF3D_PROFILE_SCOPE_DOMAIN("renderer/cache/planar-shadow", PerformanceMonitor::Domain::Renderer);
        if (m_PlanarShadowCache == nullptr || m_AppState == nullptr ||
            m_AppState->generationManager == nullptr || m_RendererLights == nullptr) {
            return;
        }

        const bool isPlane              = m_AppState->mainModel != nullptr && m_AppState->mainModel->isGeneratedPlane;
        const auto &fieldStatistics     = m_AppState->generationManager->GetFieldStatisticsResult();
        const float fieldMinimum        = fieldStatistics.valid ? fieldStatistics.minimum : 0.0f;
        const float fieldMaximum        = fieldStatistics.valid ? fieldStatistics.maximum : 0.0f;
        const float solidDepth          = isPlane ? std::max(m_AppState->mainModel->planeSolidDepth, 0.0001f) : 0.0f;
        const float terrainWorldSize    = std::max(std::abs(m_AppState->mainMap.tileSize) * 2.0f, 0.0001f);
        const float terrainHeightOffset = isPlane ? -fieldMinimum + solidDepth : 0.0f;
        m_PlanarShadowCache->Update(
            isPlane ? m_AppState->generationManager->GetHeightPyramid() : nullptr,
            m_AppState->generationManager->GetTerrainRevision(),
            m_RendererLights->GetSunDirection(),
            m_RendererLights->GetSunAngularRadius(),
            glm::vec2(-terrainWorldSize * 0.5f),
            terrainWorldSize,
            terrainHeightOffset,
            fieldMaximum,
            0.0f);
    }

    TerrainMaterial RendererManager::GetTerrainMaterial() const
    {
        const auto surface = m_TerrainInspector.Root().Scope("TerrainMaterial");
        const auto cavity  = m_TerrainInspector.Root().Scope("TerrainCavity");
        TerrainMaterial material;
        material.albedo           = surface.Get<glm::vec3>("BaseColor", material.albedo);
        material.sideAlbedo       = surface.Get<glm::vec3>("SideColor", material.albedo);
        material.roughness        = surface.Get<float>("Roughness", material.roughness);
        material.specular         = surface.Get<float>("Specular", material.specular);
        material.cavityEnabled    = cavity.Get<bool>("CavityEnabled", material.cavityEnabled);
        material.creaseDarkening  = cavity.Get<float>("CreaseDarkening", material.creaseDarkening);
        material.ridgeBrightening = cavity.Get<float>("RidgeBrightening", material.ridgeBrightening);
        return material;
    }

    void RendererManager::UpdateTerrainCavityCache()
    {
        TF3D_PROFILE_SCOPE_DOMAIN("renderer/cache/terrain-cavity", PerformanceMonitor::Domain::Renderer);
        const auto cavity = m_TerrainInspector.Root().Scope("TerrainCavity");
        if (m_TerrainCavityCache == nullptr || m_AppState == nullptr ||
            m_AppState->generationManager == nullptr || !cavity.Get<bool>("CavityEnabled", true)) {
            return;
        }

        m_TerrainCavityCache->Update(
            m_AppState->generationManager->GetHeightPyramid(),
            m_AppState->generationManager->GetTerrainRevision(),
            std::max(std::abs(m_AppState->mainMap.tileSize) * 2.0f, 0.0001f),
            std::max(cavity.Get<float>("CavityScale", 1.0f), 0.01f));
    }

    void RendererManager::UpdateHeightfieldAmbientCache()
    {
        TF3D_PROFILE_SCOPE_DOMAIN("renderer/cache/heightfield-ambient", PerformanceMonitor::Domain::Renderer);
        if (m_HeightfieldAmbientCache == nullptr || m_AppState == nullptr ||
            m_AppState->generationManager == nullptr) {
            return;
        }

        const auto terrainAoInspector     = m_TerrainInspector.Root().Scope("TerrainAO");
        const bool enableAmbientAo        = terrainAoInspector.Get<bool>("TerrainAOEnabled", true);
        const float ambientAoRadiusFactor = terrainAoInspector.Get<float>("TerrainAORadiusFactor", 0.12f);
        m_HeightfieldAmbientCache->SetEnabled(enableAmbientAo);
        const float terrainWorldSize = std::max(std::abs(m_AppState->mainMap.tileSize) * 2.0f, 0.0001f);
        if (!enableAmbientAo) {
            return;
        }

        m_HeightfieldAmbientCache->Update(
            m_AppState->generationManager->GetHeightPyramid(),
            m_AppState->generationManager->GetTerrainRevision(),
            terrainWorldSize,
            terrainWorldSize * ambientAoRadiusFactor);
    }

    void RendererManager::UpdateHeightfieldGICache()
    {
        TF3D_PROFILE_SCOPE_DOMAIN("renderer/cache/heightfield-gi", PerformanceMonitor::Domain::Renderer);
        if (m_HeightfieldGICache == nullptr || m_AppState == nullptr ||
            m_AppState->generationManager == nullptr || m_RendererLights == nullptr ||
            m_RendererSky == nullptr) {
            return;
        }

        const auto terrainGiInspector             = m_TerrainInspector.Root().Scope("TerrainGI");
        const bool enableTerrainGI                = terrainGiInspector.Get<bool>("TerrainGIEnabled", false);
        const int32_t terrainGIResolution         = terrainGiInspector.Get<int32_t>("TerrainGIResolution", 128);
        const int32_t terrainGITargetSamples      = terrainGiInspector.Get<int32_t>("TerrainGITargetSamples", 32);
        const int32_t terrainGISamplesPerDispatch = terrainGiInspector.Get<int32_t>("TerrainGISamplesPerDispatch", 1);
        m_HeightfieldGICache->SetEnabled(enableTerrainGI);
        if (!enableTerrainGI) {
            return;
        }

        const bool hasSkyLight          = m_RendererLights->IsSkyLightEnabled() && m_RendererSky->IsSkyReady();
        const bool hasTerrainSelfShadow = m_TerrainSelfShadow != nullptr && m_TerrainSelfShadow->IsReady();
        m_HeightfieldGICache->Update(
            m_AppState->generationManager->GetHeightPyramid(),
            m_AppState->generationManager->GetTerrainRevision(),
            std::max(std::abs(m_AppState->mainMap.tileSize) * 2.0f, 0.0001f),
            m_RendererLights->GetSunDirection(),
            m_RendererLights->GetSunColor(),
            m_RendererLights->GetSunIntensity(),
            hasSkyLight,
            m_RendererLights->GetSkyLightIntensity(),
            hasSkyLight ? m_RendererSky->GetSkyboxMap() : -1,
            hasSkyLight ? m_RendererSky->GetIrradianceMap() : -1,
            m_RendererSky->GetRevision(),
            GetTerrainMaterial().albedo,
            hasTerrainSelfShadow,
            hasTerrainSelfShadow ? static_cast<int32_t>(m_TerrainSelfShadow->GetRendererID()) : -1,
            terrainGIResolution,
            terrainGITargetSamples,
            terrainGISamplesPerDispatch);
    }

    void RendererManager::Render(RendererViewport *viewport)
    {
        TF3D_PROFILE_SCOPE_DOMAIN("renderer/viewport", PerformanceMonitor::Domain::Renderer);
        TF3D_PROFILE_VALUE_DOMAIN("renderer/viewport/size", viewport->GetFrameBuffer()->GetWidth(),
                                  viewport->GetFrameBuffer()->GetHeight(), static_cast<uint64_t>(viewport->GetMode()),
                                  PerformanceMonitor::Domain::Renderer);
        {
            TF3D_PROFILE_SCOPE("renderer/setup");
            glBindFramebuffer(GL_FRAMEBUFFER, viewport->GetFrameBuffer()->GetRendererID());
            glViewport(0, 0, viewport->GetFrameBuffer()->GetWidth(), viewport->GetFrameBuffer()->GetHeight());
            glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            viewport->GetCamera().UpdateCamera();
        }

        const auto &fieldStatistics = m_AppState->generationManager->GetFieldStatisticsResult();
        const bool isPlane          = m_AppState->mainModel != nullptr && m_AppState->mainModel->isGeneratedPlane;
        const float terrainRelief   = fieldStatistics.valid ? fieldStatistics.maximum - fieldStatistics.minimum : 0.0f;
        const float solidDepth      = isPlane ? std::max(m_AppState->mainModel->planeSolidDepth, 0.0001f) : 0.0f;
        m_RendererSky->SetAtmosphereView(viewport->GetCamera().GetPosition(),
                                         std::max(std::abs(m_AppState->mainMap.tileSize) * 2.0f, 0.0001f),
                                         solidDepth, solidDepth + terrainRelief);

        const bool displayReferred = viewport->GetMode() != RendererViewportMode::Object ||
                                     GetObjectRenderer()->IsDataViewActive();
        {
            TF3D_PROFILE_SCOPE_DOMAIN("renderer/sky", PerformanceMonitor::Domain::Renderer);
            TF3D_PROFILE_GPU_SCOPE("renderer/sky/gpu");
            m_RendererSky->Render(viewport, *m_PostProcessor, displayReferred);
        }

        {
            TF3D_PROFILE_SCOPE("renderer/scene");
            auto &positionOnTerrain = viewport->GetPositionOnTerrain();
            positionOnTerrain.fill(-1.0f);
            switch (viewport->GetMode()) {
                case RendererViewportMode::Object: {
                    TF3D_PROFILE_SCOPE_DOMAIN("renderer/scene/object", PerformanceMonitor::Domain::Renderer);
                    TF3D_PROFILE_GPU_SCOPE("renderer/scene/object/gpu");
                    m_ObjectRenderer->Render(viewport);
                    if (m_SeaRenderer != nullptr && m_SeaRenderer->IsEnabled())
                        m_SeaRenderer->Render(viewport);
                } break;
                case RendererViewportMode::Wireframe: {
                    TF3D_PROFILE_SCOPE_DOMAIN("renderer/scene/wireframe", PerformanceMonitor::Domain::Renderer);
                    TF3D_PROFILE_GPU_SCOPE("renderer/scene/wireframe/gpu");
                    m_WireframeRenderer->Render(viewport);
                } break;
                case RendererViewportMode::Heightmap: {
                    TF3D_PROFILE_SCOPE_DOMAIN("renderer/scene/heightmap", PerformanceMonitor::Domain::Renderer);
                    TF3D_PROFILE_GPU_SCOPE("renderer/scene/heightmap/gpu");
                    m_HeightmapRenderer->Render(viewport);
                } break;
                case RendererViewportMode::TextureSlot: {
                    TF3D_PROFILE_SCOPE_DOMAIN("renderer/scene/texture-slot", PerformanceMonitor::Domain::Renderer);
                    TF3D_PROFILE_GPU_SCOPE("renderer/scene/texture-slot/gpu");
                    m_TextureSlotRenderer->Render(viewport);
                } break;
                default:
                    break;
            }
        }

        UpdateTerrainPicking(viewport);

        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        if (!displayReferred)
            m_RendererSky->RenderClouds(viewport, *m_RendererLights);
        m_PostProcessor->Render(viewport, displayReferred);
    }

    void RendererManager::UpdateTerrainPicking(RendererViewport *viewport)
    {
        TF3D_PROFILE_SCOPE_DOMAIN("renderer/picking/heightfield-ray", PerformanceMonitor::Domain::Renderer);
        if (viewport == nullptr || viewport->GetMode() != RendererViewportMode::Object ||
            m_AppState == nullptr || m_AppState->generationManager == nullptr ||
            m_AppState->mainModel == nullptr || !m_AppState->mainModel->isGeneratedPlane) {
            return;
        }

        const auto &mousePosition = viewport->GetMousePosition();
        const glm::vec2 viewportSize(viewport->GetWidth(), viewport->GetHeight());
        if (mousePosition[0] < 0.0f || mousePosition[0] > 1.0f ||
            mousePosition[1] < 0.0f || mousePosition[1] > 1.0f ||
            viewportSize.x <= 0.0f || viewportSize.y <= 0.0f) {
            return;
        }

        const auto ray = viewport->GetCamera().ScreenToWorldRay(
            glm::vec2(mousePosition[0], mousePosition[1]) * viewportSize, viewportSize);
        if (!ray.has_value())
            return;

        auto *heightPyramid = m_AppState->generationManager->GetHeightPyramid();
        if (heightPyramid == nullptr)
            return;

        const auto &fieldStatistics  = m_AppState->generationManager->GetFieldStatisticsResult();
        const float fieldMinimum     = fieldStatistics.valid ? fieldStatistics.minimum : 0.0f;
        const float solidDepth       = std::max(m_AppState->mainModel->planeSolidDepth, 0.0001f);
        const float planeHalfExtent  = std::max(std::abs(m_AppState->mainModel->generatedPlaneScale), 0.0001f);
        const float terrainWorldSize = planeHalfExtent * 2.0f;
        const glm::vec2 terrainMinimumXZ(-terrainWorldSize * 0.5f);
        const float terrainHeightOffset = -fieldMinimum + solidDepth;

        generators::HeightfieldRayHit hit;
        if (!heightPyramid->IntersectWorldRay(ray->origin, ray->direction, terrainMinimumXZ,
                                              glm::vec2(terrainWorldSize), terrainHeightOffset, hit)) {
            return;
        }

        auto &positionOnTerrain = viewport->GetPositionOnTerrain();
        positionOnTerrain[0]    = hit.terrainUv.x;
        positionOnTerrain[1]    = hit.terrainUv.y;
        positionOnTerrain[2]    = hit.terrainHeight;
        positionOnTerrain[3]    = hit.distance;
    }

    void RendererManager::ShowSettings()
    {
        if (m_AppState != nullptr && m_AppState->windows.rendererSettings) {
            ImGui::Begin("Renderer Settings", &m_AppState->windows.rendererSettings);
            ImGui::PushID("Renderer Settings");
            ShowLooks();
            if (ImGui::CollapsingHeader("Core Settings")) {
                if (ImGui::BeginTabBar("Core Settings Type")) {
                    if (ImGui::BeginTabItem("Object")) {
                        ImGui::PushID("Core Settings Type->Object");
                        m_ObjectRenderer->ShowSettings();
                        ImGui::PopID();
                        ImGui::EndTabItem();
                    }
                    if (ImGui::BeginTabItem("Wireframe")) {
                        ImGui::PushID("Core Settings Type->Wireframe");
                        m_WireframeRenderer->ShowSettings();
                        ImGui::PopID();
                        ImGui::EndTabItem();
                    }
                    if (ImGui::BeginTabItem("Heightmap")) {
                        ImGui::PushID("Core Settings Type->Heightmap");
                        m_HeightmapRenderer->ShowSettings();
                        ImGui::PopID();
                        ImGui::EndTabItem();
                    }
                    if (ImGui::BeginTabItem("Texture Slot")) {
                        ImGui::PushID("Core Settings Type->Texture Slot");
                        m_TextureSlotRenderer->ShowSettings();
                        ImGui::PopID();
                        ImGui::EndTabItem();
                    }
                    ImGui::EndTabBar();
                }
            }
            ImGui::PopID();
            ImGui::Separator();
            ImGui::PushID("Items Settings");
            if (ImGui::CollapsingHeader("Items")) {
                if (ImGui::BeginTabBar("Items Settings")) {
                    if (ImGui::BeginTabItem("Terrain")) {
                        ImGui::PushID("Terrain");
                        m_TerrainInspector.Render();
                        if (m_HeightfieldGICache != nullptr) {
                            ImGui::Text("GI Progress: %.1f%% (%d / %d)",
                                        m_HeightfieldGICache->GetProgress() * 100.0f,
                                        m_HeightfieldGICache->GetAccumulatedSamples(),
                                        m_HeightfieldGICache->GetTargetSamples());
                        }
                        ImGui::PopID();
                        ImGui::EndTabItem();
                    }
                    if (ImGui::BeginTabItem("Lights")) {
                        ImGui::PushID("Lights");
                        m_RendererLights->ShowSettings();
                        ImGui::PopID();
                        ImGui::EndTabItem();
                    }
                    if (ImGui::BeginTabItem("Sky")) {
                        ImGui::PushID("Sky");
                        m_RendererSky->ShowSettings();
                        ImGui::PopID();
                        ImGui::EndTabItem();
                    }
                    if (ImGui::BeginTabItem("Image")) {
                        ImGui::PushID("Image");
                        m_PostProcessor->ShowSettings();
                        ImGui::PopID();
                        ImGui::EndTabItem();
                    }
                    if (ImGui::BeginTabItem("Sea")) {
                        ImGui::PushID("Sea");
                        if (m_SeaRenderer != nullptr)
                            m_SeaRenderer->ShowSettings();
                        ImGui::PopID();
                        ImGui::EndTabItem();
                    }
                    if (ImGui::BeginTabItem("Objects")) {
                        ImGui::PushID("Objects");
                        ImGui::PopID();
                        ImGui::EndTabItem();
                    }
                    ImGui::EndTabBar();
                }
            }
            ImGui::PopID();
            ImGui::Separator();
            ImGui::End();
        }
    }

    exporters::SerializerNode RendererManager::SaveTerrainSettings() const
    {
        auto data      = m_TerrainInspector.SaveState();
        auto terrainGI = data->Get<exporters::SerializerNode>("TerrainGI");
        if (!terrainGI) {
            terrainGI = exporters::CreateSerializerNode();
            data->Set("TerrainGI", terrainGI);
        }
        if (m_HeightfieldGICache != nullptr) {
            terrainGI->Set("Progress", m_HeightfieldGICache->GetProgress());
            terrainGI->Set("AccumulatedSamples", m_HeightfieldGICache->GetAccumulatedSamples());
            terrainGI->Set("Ready", m_HeightfieldGICache->IsReady());
        }
        data->Set("TerrainGI", terrainGI);
        return data;
    }

    bool RendererManager::LoadTerrainSettings(exporters::SerializerNode data)
    {
        if (!data) {
            TF3D_LOG_ERROR("Cannot load terrain renderer settings from an empty serializer node");
            return false;
        }

        nlohmann::json stateJson = data->ToJson();
        if (stateJson.contains("TerrainGI") && stateJson["TerrainGI"].is_object()) {
            stateJson["TerrainGI"].erase("Progress");
            stateJson["TerrainGI"].erase("AccumulatedSamples");
            stateJson["TerrainGI"].erase("Ready");
        }

        const auto previousState = m_TerrainInspector.SaveState();
        if (!m_TerrainInspector.LoadState(exporters::CreateSerializerNodeFromJson(stateJson))) {
            m_TerrainInspector.LoadState(previousState);
            return false;
        }

        return true;
    }
} // namespace tf3d::renderer
