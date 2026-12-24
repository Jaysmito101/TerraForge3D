#include "Misc/ViewportManager.h"
#include "Base/Base.h"
#include "Data/ApplicationState.h"
#include "Profiler.h"
#include "UI/ImGuiComponents.h"
#include "Utils/Utils.h"

#include <cmath>
#include <string>

namespace tf3d::misc
{

    namespace
    {

        ImVec2 IconPoint(const ImVec2 &center, float scale, float x, float y)
        {
            return ImVec2(center.x + (x - 12.0f) * scale, center.y + (y - 12.0f) * scale);
        }

        void DrawGenerationStatusOverlay(const generators::GenerationCanvasStatus &status,
                                         const ImVec2 &imageMin,
                                         const ImVec2 &imageMax)
        {
            if (!status.hasOutput && !status.isGenerating) {
                return;
            }

            const bool isPreview        = status.hasOutput && !status.outputIsCurrent;
            const char *label           = !status.hasOutput     ? "BUILDING"
                                          : isPreview           ? "PREVIEW"
                                          : status.isGenerating ? "UPDATING"
                                                                : "CURRENT";
            const ImU32 statusColor     = isPreview ? IM_COL32(248, 184, 95, 255) : IM_COL32(130, 220, 170, 255);
            const ImU32 spinnerColor    = isPreview ? statusColor : IM_COL32(130, 190, 255, 255);
            constexpr float panelWidth  = 108.0f;
            constexpr float panelHeight = 32.0f;
            constexpr float margin      = 12.0f;
            constexpr float iconScale   = 0.75f;
            constexpr float lineWidth   = 2.0f * iconScale;
            constexpr float fontSize    = 13.5f;
            const ImVec2 panelMin(imageMax.x - panelWidth - margin, imageMin.y + margin);
            const ImVec2 panelMax(panelMin.x + panelWidth, panelMin.y + panelHeight);
            ImDrawList *drawList = ImGui::GetWindowDrawList();
            drawList->AddRectFilled(panelMin, panelMax, IM_COL32(18, 22, 30, 230), 7.0f);
            drawList->AddRect(panelMin, panelMax, IM_COL32(255, 255, 255, 24), 7.0f, ImDrawFlags_None, 1.0f);

            // Match the 24-unit, 2px line proportions used by Lucide's eye, circle-check, and loader-circle icons.
            const ImVec2 iconCenter(panelMin.x + 16.0f, panelMin.y + panelHeight * 0.5f);
            if (!status.hasOutput) {
                drawList->PathClear();
                drawList->PathLineTo(IconPoint(iconCenter, iconScale, 8.0f, 3.0f));
                drawList->PathLineTo(IconPoint(iconCenter, iconScale, 12.0f, 11.0f));
                drawList->PathLineTo(IconPoint(iconCenter, iconScale, 17.0f, 6.0f));
                drawList->PathLineTo(IconPoint(iconCenter, iconScale, 24.0f, 20.0f));
                drawList->PathLineTo(IconPoint(iconCenter, iconScale, 0.0f, 20.0f));
                drawList->PathStroke(spinnerColor, ImDrawFlags_Closed, lineWidth);
            } else if (isPreview) {
                drawList->PathClear();
                drawList->PathLineTo(IconPoint(iconCenter, iconScale, 2.0f, 12.0f));
                drawList->PathBezierCubicCurveTo(IconPoint(iconCenter, iconScale, 5.5f, 4.5f),
                                                 IconPoint(iconCenter, iconScale, 18.5f, 4.5f),
                                                 IconPoint(iconCenter, iconScale, 22.0f, 12.0f), 16);
                drawList->PathBezierCubicCurveTo(IconPoint(iconCenter, iconScale, 18.5f, 19.5f),
                                                 IconPoint(iconCenter, iconScale, 5.5f, 19.5f),
                                                 IconPoint(iconCenter, iconScale, 2.0f, 12.0f), 16);
                drawList->PathStroke(statusColor, ImDrawFlags_Closed, lineWidth);
                drawList->AddCircle(IconPoint(iconCenter, iconScale, 12.0f, 12.0f), 3.0f * iconScale,
                                    statusColor, 20, lineWidth);
            } else {
                drawList->AddCircle(iconCenter, 10.0f * iconScale, statusColor, 32, lineWidth);
                drawList->PathClear();
                drawList->PathLineTo(IconPoint(iconCenter, iconScale, 9.0f, 12.0f));
                drawList->PathLineTo(IconPoint(iconCenter, iconScale, 11.0f, 14.0f));
                drawList->PathLineTo(IconPoint(iconCenter, iconScale, 15.0f, 10.0f));
                drawList->PathStroke(statusColor, ImDrawFlags_None, lineWidth);
            }

            drawList->AddText(ImGui::GetFont(), fontSize,
                              ImVec2(panelMin.x + 31.0f, panelMin.y + (panelHeight - fontSize) * 0.5f),
                              IM_COL32(235, 239, 246, 255), label);

            if (status.isGenerating) {
                const ImVec2 spinnerCenter(panelMax.x - 14.0f, panelMin.y + panelHeight * 0.5f);
                const float angle  = static_cast<float>(ImGui::GetTime() * 4.5);
                const float radius = 9.0f * iconScale;
                drawList->PathClear();
                drawList->PathArcTo(spinnerCenter, radius, angle, angle + 5.0f, 36);
                drawList->PathStroke(spinnerColor, ImDrawFlags_None, lineWidth);
                drawList->AddCircleFilled(ImVec2(spinnerCenter.x + std::cos(angle) * radius,
                                                 spinnerCenter.y + std::sin(angle) * radius),
                                          lineWidth * 0.5f, spinnerColor, 8);
                drawList->AddCircleFilled(ImVec2(spinnerCenter.x + std::cos(angle + 5.0f) * radius,
                                                 spinnerCenter.y + std::sin(angle + 5.0f) * radius),
                                          lineWidth * 0.5f, spinnerColor, 8);
            }
        }

    } // namespace

    ViewportManager::ViewportManager(ApplicationState *appState)
    {
        static uint32_t s_ViewportID = 1;
        this->m_ID                   = s_ViewportID++;
        this->m_AppState             = appState;
        this->m_RendererViewport     = new renderer::RendererViewport();
        TF3D_PROFILE_SET_METADATA("viewport/" + std::to_string(m_ID) + "/render-size",
                                  std::to_string(m_RendererViewport->GetWidth()) + "x" +
                                      std::to_string(m_RendererViewport->GetHeight()));
    }

    ViewportManager::~ViewportManager()
    {
        delete this->m_RendererViewport;
    }

    bool *ViewportManager::GetVisibilityState()
    {
        if (m_AppState == nullptr || m_ID == 0 || m_ID > MAX_VIEWPORT_COUNT)
            return nullptr;
        return &m_AppState->windows.viewportVisible[m_ID - 1];
    }

    bool ViewportManager::IsVisible() const
    {
        if (m_AppState == nullptr || m_ID == 0 || m_ID > MAX_VIEWPORT_COUNT)
            return false;
        return m_AppState->windows.viewportVisible[m_ID - 1];
    }

    bool *ViewportManager::IsVisiblePtr()
    {
        return GetVisibilityState();
    }

    void ViewportManager::SetVisible(bool visible)
    {
        if (bool *visibility = GetVisibilityState())
            *visibility = visible;
    }

    SerializerNode ViewportManager::Save() const
    {
        SerializerNode state    = m_RendererViewport->Save();
        SerializerNode viewport = CreateSerializerNode();
        viewport->Set("ID", static_cast<int>(m_ID));
        viewport->Set("Visible", IsVisible());
        viewport->Set("Active", m_IsActive);
        viewport->Set("ControlEnabled", m_IsControlEnabled);
        viewport->Set("AutoCalculateAspectRatio", m_AutoCalculateAspectRatio);

        SerializerNode display = CreateSerializerNode();
        display->Set("Width", m_Width);
        display->Set("Height", m_Height);
        viewport->Set("Display", display);
        state->Set("Viewport", viewport);
        return state;
    }

    void ViewportManager::Load(const SerializerNode &data)
    {
        if (!data)
            return;

        if (const SerializerNode viewport = data->Get<SerializerNode>("Viewport")) {
            SetVisible(viewport->Get<bool>("Visible", IsVisible()));
            m_IsActive                 = viewport->Get<bool>("Active", m_IsActive);
            m_IsControlEnabled         = viewport->Get<bool>("ControlEnabled", m_IsControlEnabled);
            m_AutoCalculateAspectRatio = viewport->Get<bool>(
                "AutoCalculateAspectRatio", m_AutoCalculateAspectRatio);
            if (const SerializerNode display = viewport->Get<SerializerNode>("Display")) {
                m_Width  = display->Get<float>("Width", m_Width);
                m_Height = display->Get<float>("Height", m_Height);
            }
        }
        m_RendererViewport->Load(data);
    }

    void ViewportManager::Update()
    {
        TF3D_PROFILE_SCOPE_LAZY_DOMAIN(std::string("viewport/") + std::to_string(m_ID) + "/update", PerformanceMonitor::Domain::Renderer);
        TF3D_PROFILE_VALUE_DOMAIN("renderer/viewports/active", 1, 0, 0, PerformanceMonitor::Domain::Renderer);
        if (m_AutoCalculateAspectRatio) {
            m_RendererViewport->GetCamera().SetAspectRatio(m_Width / (m_Height + 0.000000001f));
        }

        if (IsVisible()) {
            const ImVec2 framebufferScale = ImGui::GetIO().DisplayFramebufferScale;
            const float scaleX            = std::max(framebufferScale.x, 1.0f);
            const float scaleY            = std::max(framebufferScale.y, 1.0f);
            constexpr float renderScale   = 1.5f;
            const uint32_t renderWidth    = static_cast<uint32_t>(std::max(m_Width * scaleX * renderScale, 1.0f));
            const uint32_t renderHeight   = static_cast<uint32_t>(std::max(m_Height * scaleY * renderScale, 1.0f));
            if (renderWidth != static_cast<uint32_t>(m_RendererViewport->GetWidth()) ||
                renderHeight != static_cast<uint32_t>(m_RendererViewport->GetHeight())) {
                const std::string metadataKey = "viewport/" + std::to_string(m_ID) + "/render-size";
                TF3D_PROFILE_SET_METADATA(metadataKey,
                                          std::to_string(renderWidth) + "x" + std::to_string(renderHeight));
            }
            {
                TF3D_PROFILE_SCOPE_LAZY_DOMAIN(std::string("viewport/") + std::to_string(m_ID) + "/resize", PerformanceMonitor::Domain::Renderer);
                m_RendererViewport->ResizeTo(renderWidth, renderHeight);
            }
            this->m_AppState->rendererManager->Render(this->m_RendererViewport);
        } else {
            TF3D_PROFILE_SCOPE_LAZY_DOMAIN(std::string("viewport/") + std::to_string(m_ID) + "/hidden", PerformanceMonitor::Domain::Renderer);
        }
        m_IsActive &= IsVisible();
    }

    void ViewportManager::Show()
    {
        static char s_TempBuffer[1024];
        std::sprintf(s_TempBuffer, "Viewport %d", this->m_ID);
        bool *visibility = GetVisibilityState();
        if (visibility == nullptr || !*visibility)
            return;
        TF3D_PROFILE_SCOPE_LAZY_DOMAIN(std::string("viewport/") + std::to_string(m_ID) + "/ui", PerformanceMonitor::Domain::Ui);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::Begin(s_TempBuffer, visibility);
        ImGui::PopStyleVar();
        // auto viewportMinRegion = ImGui::GetWindowContentRegionMin();
        // auto viewportMaxRegion = ImGui::GetWindowContentRegionMax();
        auto viewportOffset = ImGui::GetWindowPos() + ImGui::GetWindowContentRegionMin();
        ImGui::BeginChild("MainRender");
        m_RendererViewport->SetHovered(ImGui::IsWindowHovered());
        if (m_RendererViewport->IsHovered()) {
            ImGuiIO io = ImGui::GetIO();

            if (m_IsControlEnabled) {
                const bool usesCamera = m_RendererViewport->GetMode() == renderer::RendererViewportMode::Object ||
                                        m_RendererViewport->GetMode() == renderer::RendererViewportMode::Wireframe;
                if (usesCamera && ImGui::IsKeyPressed(ImGuiKey_Space))
                    m_RendererViewport->GetCamera().Reset();
                if (io.MouseDown[ImGuiMouseButton_Middle] && (ImGui::IsKeyDown(ImGuiKey_LeftShift) || ImGui::IsKeyDown(ImGuiKey_RightShift))) {
                    if (usesCamera) {
                        m_RendererViewport->GetCamera().Pan(io.MouseDelta.x * m_MovementSpeed, io.MouseDelta.y * m_MovementSpeed, m_Height);
                    } else {
                        const bool textureSlotMode = m_RendererViewport->GetMode() == renderer::RendererViewportMode::TextureSlot;
                        float &offsetX             = textureSlotMode ? m_RendererViewport->GetTextureSlotOffsetX() : m_RendererViewport->GetHeightmapOffsetX();
                        float &offsetY             = textureSlotMode ? m_RendererViewport->GetTextureSlotOffsetY() : m_RendererViewport->GetHeightmapOffsetY();
                        offsetX -= io.MouseDelta.x * m_MovementSpeed * 0.001f;
                        offsetY += io.MouseDelta.y * m_MovementSpeed * 0.001f;
                    }
                }
                if (io.MouseDown[ImGuiMouseButton_Middle] && !(ImGui::IsKeyDown(ImGuiKey_LeftShift) || ImGui::IsKeyDown(ImGuiKey_RightShift))) {
                    if (usesCamera) {
                        m_RendererViewport->GetCamera().Orbit(io.MouseDelta.x * m_RotationSpeed, -io.MouseDelta.y * m_RotationSpeed);
                    } else {
                        const bool textureSlotMode = m_RendererViewport->GetMode() == renderer::RendererViewportMode::TextureSlot;
                        float &offsetX             = textureSlotMode ? m_RendererViewport->GetTextureSlotOffsetX() : m_RendererViewport->GetHeightmapOffsetX();
                        float &offsetY             = textureSlotMode ? m_RendererViewport->GetTextureSlotOffsetY() : m_RendererViewport->GetHeightmapOffsetY();
                        offsetX -= io.MouseDelta.x * m_MovementSpeed * 0.001f;
                        offsetY -= io.MouseDelta.y * m_MovementSpeed * 0.001f;
                    }
                }
                if (fabs(io.MouseWheel) > 0.000001f) {
                    if (usesCamera) {
                        m_RendererViewport->GetCamera().Zoom(io.MouseWheel * m_ZoomSpeed);
                    } else {
                        float &scale = m_RendererViewport->GetMode() == renderer::RendererViewportMode::TextureSlot
                                           ? m_RendererViewport->GetTextureSlotScale()
                                           : m_RendererViewport->GetHeightmapScale();
                        scale += m_ZoomSpeed * 0.06f * io.MouseWheel;
                        scale = glm::clamp(scale, 0.0000001f, 1000000.0f);
                    }
                }
                if (usesCamera && ImGui::IsKeyPressed(ImGuiKey_F))
                    m_RendererViewport->GetCamera().Reset();

                if (ImGui::IsKeyDown(ImGuiKey_Space) && io.MouseDown[ImGuiMouseButton_Right])
                    ImGui::OpenPopup((std::string("Viewport Settings##") + std::to_string(this->m_ID)).c_str());
            }

            auto &mousePosition = m_RendererViewport->GetMousePosition();
            mousePosition[0] = m_MousePosX = (ImGui::GetIO().MousePos.x - viewportOffset.x) / m_Width;
            mousePosition[1] = m_MousePosY = (ImGui::GetIO().MousePos.y - viewportOffset.y) / m_Height;
            mousePosition[1]               = 1.0f - mousePosition[1];

        } else {
            auto &mousePosition = m_RendererViewport->GetMousePosition();
            mousePosition[0] = m_MousePosX = -1.0f;
            mousePosition[1] = m_MousePosY = -1.0f;
        }

        ImVec2 imageSize = ImGui::GetWindowSize();
        m_Width          = imageSize.x;
        m_Height         = imageSize.y;
        m_RendererViewport->SetAspectRatio(m_Width / (m_Height + 0.000000001f));
        ImGui::Image((ImTextureID)(uint64_t)m_RendererViewport->GetDisplayBuffer()->GetColorTexture(), imageSize, ImVec2(0, 1), ImVec2(1, 0));
        const ImVec2 imageMin = ImGui::GetItemRectMin();
        const ImVec2 imageMax = ImGui::GetItemRectMax();
        m_IsActive            = ImGui::IsItemHovered();
        if (m_RendererViewport->GetMode() != renderer::RendererViewportMode::TextureSlot &&
            m_AppState->generationManager != nullptr) {
            DrawGenerationStatusOverlay(m_AppState->generationManager->GetCanvasStatus(), imageMin, imageMax);
        }
        ImGui::EndChild();
        this->ShowSettingPopUp();
        ImGui::End();

        m_IsControlEnabled = true; // temp
    }

    void ViewportManager::ShowSettingPopUp()
    {
        if (ImGui::BeginPopupContextItem((std::string("Viewport Settings##") + std::to_string(this->m_ID)).c_str())) {
            static const char *viewportModesText[] =
                {
                    "Object",
                    "Wireframe",
                    "Heightmap",
                    "TextureSlot"};

            int viewportMode = static_cast<int>(m_RendererViewport->GetMode());
            ShowComboBox("Viewport Mode", &viewportMode, viewportModesText, IM_ARRAYSIZE(viewportModesText));
            m_RendererViewport->SetMode(static_cast<renderer::RendererViewportMode>(viewportMode));
            ImGui::NewLine();

            if (m_RendererViewport->GetMode() != renderer::RendererViewportMode::Heightmap && m_RendererViewport->GetMode() != renderer::RendererViewportMode::TextureSlot) {
                ImGui::Text("Camera Settings");
                ImGui::Separator();
                m_RendererViewport->GetCamera().ShowSettings();
                ImGui::Checkbox("Auto Calculate Aspect Ratio", &m_AutoCalculateAspectRatio);
            } else if (m_RendererViewport->GetMode() == renderer::RendererViewportMode::Heightmap) {
                ImGui::DragFloat("Offset X", &m_RendererViewport->GetHeightmapOffsetX(), 0.01f);
                ImGui::DragFloat("Offset Y", &m_RendererViewport->GetHeightmapOffsetY(), 0.01f);
                ImGui::DragFloat("Scale", &m_RendererViewport->GetHeightmapScale(), 0.01f);
            } else if (m_RendererViewport->GetMode() == renderer::RendererViewportMode::TextureSlot) {
                ImGui::DragFloat("Offset X", &m_RendererViewport->GetTextureSlotOffsetX(), 0.01f);
                ImGui::DragFloat("Offset Y", &m_RendererViewport->GetTextureSlotOffsetY(), 0.01f);
                ImGui::DragFloat("Scale", &m_RendererViewport->GetTextureSlotScale(), 0.01f);
            }

            if (m_RendererViewport->GetMode() == renderer::RendererViewportMode::TextureSlot) {
                auto &textureSlotDetailedMode = m_RendererViewport->GetTextureSlotDetailedMode();
                auto &textureSlot             = m_RendererViewport->GetTextureSlot();
                auto &textureSlotDetailed     = m_RendererViewport->GetTextureSlotDetailed();
                ImGui::Checkbox("Texture Slot Detailed Mode", &textureSlotDetailedMode);
                if (textureSlotDetailedMode) {
                    static const char *s_TextureSlotChannels[] = {"R", "G", "B", "A"};
                    for (int i = 0; i < 4; i++) {
                        ImGui::PushID(i);
                        ImGui::Text("Viewport Channel %s :", s_TextureSlotChannels[i]);
                        if (ImGui::DragInt("Texture Slot", &textureSlotDetailed[i].first, 0.1f, 0, 5))
                            textureSlotDetailed[i].first = glm::clamp(textureSlotDetailed[i].first, 0, 5);
                        ShowTextureSlotDetailsPopup();
                        if (ImGui::DragInt("Texture Slot Channel", &textureSlotDetailed[i].second, 0.1f, 0, 3))
                            textureSlotDetailed[i].first = glm::clamp(textureSlotDetailed[i].first, 0, 3);
                        ImGui::PopID();
                    }

                } else {
                    if (ImGui::DragInt("Texture Slot", &textureSlot, 0.1f, 0, 5))
                        textureSlot = glm::clamp(textureSlot, 0, 5);
                    ShowTextureSlotDetailsPopup();
                }
            }
            ImGui::Text("Speed Settings");
            ImGui::DragFloat("Movement Speed", &m_MovementSpeed, 0.01f);
            ImGui::DragFloat("Rotation Speed", &m_RotationSpeed, 0.01f);
            ImGui::DragFloat("Zoom Speed", &m_ZoomSpeed, 0.01f);
            ImGui::NewLine();

            ImGui::EndPopup();
        }
    }

    void ViewportManager::ShowTextureSlotDetailsPopup()
    {
        if (ImGui::BeginPopupContextItem()) {
            ImGui::Text("0 : [Heightmap, Custom, Custom, Custom]");
            ImGui::Text("1 : [Custom, Custom, Custom, Custom]");
            ImGui::Text("2 : [Custom, Custom, Custom, Custom]");
            ImGui::Text("3 : Albedo");
            ImGui::Text("4 : Normal");
            ImGui::Text("%s", "5 : [AO, Roughness, Metallic, Unused]");
            ImGui::EndPopup();
        }
    }

} // namespace tf3d::misc
