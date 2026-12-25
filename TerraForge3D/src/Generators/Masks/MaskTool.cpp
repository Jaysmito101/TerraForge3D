#include "Generators/Masks/MaskTool.h"

#include "Data/ApplicationState.h"
#include "Generators/GeneratorTexture.h"
#include "Renderer/ObjectRenderer.h"
#include "UI/ImGuiComponents.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace tf3d::generators
{

    namespace
    {
        bool IsValidStrokeMode(MaskStrokeMode mode, bool allowNegativeValues)
        {
            switch (mode) {
                case MaskStrokeMode::Paint:
                case MaskStrokeMode::Erase:
                    return true;
                case MaskStrokeMode::PaintNegative:
                    return allowNegativeValues;
            }
            return false;
        }

        bool IsValidStrokePoint(const glm::vec2 &point)
        {
            return std::isfinite(point.x) && std::isfinite(point.y) &&
                   point.x >= 0.0f && point.x <= 1.0f &&
                   point.y >= 0.0f && point.y <= 1.0f;
        }

        void ShowTooltip(const char *text)
        {
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", text);
        }
    } // namespace

    MaskTool *MaskTool::s_CurrentlyEditingMaskTool = nullptr;
    MaskTool::SharedBrush MaskTool::s_Brush;

    MaskTool::MaskTool(tf3d::data::ApplicationState *state,
                       glm::vec3 vizColor,
                       bool allowNegativeValues)
        : m_AppState(state),
          m_AllowNegativeValues(allowNegativeValues),
          m_VizColor(vizColor)
    {
    }

    MaskTool::~MaskTool()
    {
        if (s_CurrentlyEditingMaskTool == this)
            s_CurrentlyEditingMaskTool = nullptr;
    }

    MaskTool::MaskTool(MaskTool &&other) noexcept
        : m_AppState(other.m_AppState),
          m_AllowNegativeValues(other.m_AllowNegativeValues),
          m_Strokes(std::move(other.m_Strokes)),
          m_ActiveStroke(std::move(other.m_ActiveStroke)),
          m_HasActiveStroke(other.m_HasActiveStroke),
          m_VizColor(other.m_VizColor),
          m_InvertPreview(other.m_InvertPreview),
          m_PreviewVisible(other.m_PreviewVisible),
          m_DrawSettings(other.m_DrawSettings),
          m_RequireUpdation(other.m_RequireUpdation),
          m_IsEditing(other.m_IsEditing),
          m_PreviousBrushMode(other.m_PreviousBrushMode)
    {
        if (s_CurrentlyEditingMaskTool == &other)
            s_CurrentlyEditingMaskTool = this;
        other.m_AppState        = nullptr;
        other.m_HasActiveStroke = false;
        other.m_IsEditing       = false;
    }

    MaskTool &MaskTool::operator=(MaskTool &&other) noexcept
    {
        if (this == &other)
            return *this;

        if (s_CurrentlyEditingMaskTool == this)
            s_CurrentlyEditingMaskTool = nullptr;

        m_AppState            = other.m_AppState;
        m_AllowNegativeValues = other.m_AllowNegativeValues;
        m_Strokes             = std::move(other.m_Strokes);
        m_ActiveStroke        = std::move(other.m_ActiveStroke);
        m_HasActiveStroke     = other.m_HasActiveStroke;
        m_VizColor            = other.m_VizColor;
        m_InvertPreview       = other.m_InvertPreview;
        m_PreviewVisible      = other.m_PreviewVisible;
        m_DrawSettings        = other.m_DrawSettings;
        m_RequireUpdation     = other.m_RequireUpdation;
        m_IsEditing           = other.m_IsEditing;
        m_PreviousBrushMode   = other.m_PreviousBrushMode;

        if (s_CurrentlyEditingMaskTool == &other)
            s_CurrentlyEditingMaskTool = this;
        other.m_AppState        = nullptr;
        other.m_HasActiveStroke = false;
        other.m_IsEditing       = false;
        return *this;
    }

    void MaskTool::OnResolutionChanged()
    {
        FinishActiveStroke();
        m_RequireUpdation = true;
    }

    SerializerNode MaskTool::Save() const
    {
        auto node = CreateSerializerNode();
        node->Set("InvertPreview", m_InvertPreview);
        node->Set("PreviewVisible", m_PreviewVisible);

        std::vector<SerializerNode> strokes;
        strokes.reserve(m_Strokes.size() + (m_HasActiveStroke ? 1 : 0));
        const auto appendStroke = [&strokes](const MaskStroke &stroke) {
            auto strokeNode = CreateSerializerNode();
            strokeNode->Set("Points", stroke.points);
            strokeNode->Set("Strength", stroke.strength);
            strokeNode->Set("Size", stroke.size);
            strokeNode->Set("Falloff", stroke.falloff);
            strokeNode->Set("Mode", static_cast<int>(stroke.mode));
            strokes.push_back(std::move(strokeNode));
        };
        for (const auto &stroke : m_Strokes)
            appendStroke(stroke);
        if (m_HasActiveStroke)
            appendStroke(m_ActiveStroke);
        node->Set("Strokes", strokes);
        return node;
    }

    void MaskTool::Load(SerializerNode data)
    {
        if (data == nullptr)
            return;

        FinishActiveStroke();
        m_Strokes.clear();
        for (const auto &strokeNode : data->Get<std::vector<SerializerNode>>("Strokes")) {
            if (strokeNode == nullptr)
                continue;
            MaskStroke stroke;
            stroke.points   = strokeNode->Get<std::vector<glm::vec2>>("Points");
            stroke.strength = strokeNode->Get<float>("Strength", 0.0f);
            stroke.size     = strokeNode->Get<float>("Size", 0.0f);
            stroke.falloff  = strokeNode->Get<float>("Falloff", 0.0f);
            stroke.mode     = static_cast<MaskStrokeMode>(
                glm::clamp(strokeNode->Get<int>("Mode", 0), 0, m_AllowNegativeValues ? 2 : 1));
            if (!stroke.points.empty())
                m_Strokes.push_back(std::move(stroke));
        }

        m_InvertPreview  = data->Get<bool>("InvertPreview", m_InvertPreview);
        m_PreviewVisible = data->Get<bool>("PreviewVisible", m_PreviewVisible);
        m_IsEditing      = false;
        if (s_CurrentlyEditingMaskTool == this)
            s_CurrentlyEditingMaskTool = nullptr;
        m_RequireUpdation = true;
    }

    void MaskTool::FinishActiveStroke()
    {
        if (!m_HasActiveStroke)
            return;
        if (!m_ActiveStroke.points.empty())
            m_Strokes.emplace_back(std::move(m_ActiveStroke));
        m_ActiveStroke    = MaskStroke{};
        m_HasActiveStroke = false;
        m_RequireUpdation = true;
    }

    bool MaskTool::UndoLastStroke()
    {
        if (m_HasActiveStroke) {
            m_ActiveStroke    = MaskStroke{};
            m_HasActiveStroke = false;
            m_RequireUpdation = true;
            return true;
        }
        if (m_Strokes.empty())
            return false;

        m_Strokes.pop_back();
        m_RequireUpdation = true;
        return true;
    }

    void MaskTool::StartActiveStroke(const glm::vec2 &position)
    {
        m_ActiveStroke          = MaskStroke{};
        m_ActiveStroke.strength = glm::clamp(s_Brush.strength, 0.0f, 1.0f);
        m_ActiveStroke.size     = glm::max(s_Brush.size, 0.000001f);
        m_ActiveStroke.falloff  = glm::clamp(s_Brush.falloff, 0.0f, 1.0f);
        m_ActiveStroke.mode     = static_cast<MaskStrokeMode>(
            glm::clamp(m_DrawSettings.m_BrushMode, 0, m_AllowNegativeValues ? 2 : 1));
        m_ActiveStroke.points.push_back(position);
        m_HasActiveStroke = true;
    }

    void MaskTool::AppendActiveStrokePoint(const glm::vec2 &position, int resolution)
    {
        if (!m_HasActiveStroke) {
            StartActiveStroke(position);
            return;
        }

        const float sampleSpacing = glm::max(0.5f / static_cast<float>(glm::max(resolution, 1)), 0.0005f);
        if (glm::length(position - m_ActiveStroke.points.back()) >= sampleSpacing)
            m_ActiveStroke.points.push_back(position);
    }

    bool MaskTool::ApplyDrawing(int resolution)
    {
        if (!m_IsEditing) {
            FinishActiveStroke();
            return false;
        }

        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            const bool hadStroke = m_HasActiveStroke;
            FinishActiveStroke();
            return hadStroke;
        }
        if (m_DrawSettings.m_BrushPositionX < 0.0f || m_DrawSettings.m_BrushPositionX > 1.0f ||
            m_DrawSettings.m_BrushPositionY < 0.0f || m_DrawSettings.m_BrushPositionY > 1.0f) {
            FinishActiveStroke();
            return false;
        }

        const glm::vec2 currentPosition(m_DrawSettings.m_BrushPositionX, m_DrawSettings.m_BrushPositionY);
        AppendActiveStrokePoint(currentPosition, resolution);
        m_RequireUpdation = true;
        return true;
    }

    void MaskTool::UpdateViewportOverlay(GeneratorTexture *maskTexture, bool showBrush, bool showMask)
    {
        if (m_AppState == nullptr || m_AppState->rendererManager == nullptr)
            return;

        m_DrawSettings.m_BrushSize       = s_Brush.size;
        m_DrawSettings.m_BrushStrength   = s_Brush.strength;
        m_DrawSettings.m_BrushFalloff    = s_Brush.falloff;
        m_DrawSettings.m_MaskTexture     = maskTexture != nullptr ? maskTexture->GetRendererID() : -1;
        m_DrawSettings.m_MaskColor       = m_VizColor;
        m_DrawSettings.m_ShowMask        = showMask;
        m_DrawSettings.m_InvertMask      = m_InvertPreview;
        m_DrawSettings.m_SignedMask      = m_AllowNegativeValues;
        m_DrawSettings.m_ShowBrushCursor = showBrush;
        m_AppState->rendererManager->GetObjectRenderer()->SetDrawBrushSettings(&m_DrawSettings);
    }

    void MaskTool::ShowViewSettings(GeneratorTexture *previewTexture)
    {
        if (previewTexture != nullptr) {
            const float previewSize = glm::clamp(ImGui::GetContentRegionAvail().x * 0.4f, 96.0f, 160.0f);
            ImGui::Image(previewTexture->GetTextureID(), ImVec2(previewSize, previewSize));
            if (m_AllowNegativeValues)
                ShowTooltip("Blue is negative, red is positive, gray is zero.");
            ImGui::SameLine();
        }

        ImGui::BeginGroup();
        ImGui::TextDisabled("View only");
        ImGui::Checkbox("Show on terrain", &m_PreviewVisible);
        ShowTooltip("The mask is always shown while editing.");
        ImGui::Checkbox("Invert view", &m_InvertPreview);
        ShowTooltip("Flips the colors shown here and on the terrain. The mask itself does not change.");
        ImGui::EndGroup();
    }

    bool MaskTool::ShowStrokeActions()
    {
        const ImGuiStyle &style     = ImGui::GetStyle();
        const float editButtonWidth = ImGui::CalcTextSize("Edit mask").x + style.FramePadding.x * 2.0f;
        if (ImGui::Button(m_IsEditing ? "Done###ToggleEditing" : "Edit mask###ToggleEditing",
                          ImVec2(editButtonWidth, 0.0f))) {
            if (m_IsEditing)
                StopEditing();
            else
                StartEditing();
        }

        bool changed          = false;
        const bool hasStrokes = m_HasActiveStroke || !m_Strokes.empty();
        ImGui::SameLine();
        ImGui::BeginDisabled(!hasStrokes);
        if (ImGui::Button("Undo"))
            changed |= UndoLastStroke();
        ShowTooltip("Removes the last stroke. Ctrl+Z while editing.");
        ImGui::SameLine();
        if (ImGui::Button("Clear"))
            ImGui::OpenPopup("Clear strokes");
        ImGui::EndDisabled();

        if (ImGui::BeginPopup("Clear strokes")) {
            ImGui::TextUnformatted("Delete every stroke? This cannot be undone.");
            if (ImGui::Button("Delete strokes")) {
                changed |= ClearStrokes();
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel"))
                ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }

        return changed;
    }

    void MaskTool::ShowBrushSettings()
    {
        int brushMode    = glm::clamp(m_DrawSettings.m_BrushMode, 0, m_AllowNegativeValues ? 2 : 1);
        bool modeChanged = ImGui::RadioButton(m_AllowNegativeValues ? "Paint positive" : "Paint", &brushMode, 0);
        ImGui::SameLine();
        modeChanged |= ImGui::RadioButton("Erase", &brushMode, 1);
        ShowTooltip("Hold Ctrl to erase.");
        if (m_AllowNegativeValues) {
            ImGui::SameLine();
            modeChanged |= ImGui::RadioButton("Paint negative", &brushMode, 2);
            ShowTooltip("Hold Shift to paint negative values.");
        }
        m_DrawSettings.m_BrushMode = brushMode;
        if (modeChanged)
            m_PreviousBrushMode = brushMode;

        ImGui::SliderFloat("Brush size", &s_Brush.size, 0.005f, 2.0f);
        ShowTooltip("Shift+R and scroll. The brush is shared by all masks.");
        ImGui::SliderFloat("Falloff", &s_Brush.falloff, 0.0f, 1.0f);
        ShowTooltip("Shift+F and scroll. The brush is shared by all masks.");
        ImGui::SliderFloat("Strength", &s_Brush.strength, 0.0f, 1.0f);
        ShowTooltip("Shift+S and scroll. The brush is shared by all masks.");
    }

    void MaskTool::StartEditing()
    {
        if (s_CurrentlyEditingMaskTool != nullptr)
            s_CurrentlyEditingMaskTool->StopEditing();
        m_IsEditing                = true;
        s_CurrentlyEditingMaskTool = this;
    }

    void MaskTool::StopEditing()
    {
        FinishActiveStroke();
        m_IsEditing = false;
        if (s_CurrentlyEditingMaskTool == this)
            s_CurrentlyEditingMaskTool = nullptr;
    }

    bool MaskTool::ShowStrokeSettings()
    {
        const bool changed = ShowStrokeActions();
        ImGui::TextDisabled("%s", m_IsEditing ? "Drag on the terrain to paint." : "Press Edit mask to start painting.");
        ShowBrushSettings();
        return changed;
    }

    bool MaskTool::UpdateInteraction(GeneratorTexture *maskTexture, bool showViewportMask)
    {
        bool changed = std::exchange(m_RequireUpdation, false);
        if (m_IsEditing && ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Z))
            changed |= UndoLastStroke();

        const int resolution = maskTexture != nullptr ? glm::max(maskTexture->GetWidth(), 1) : 1;

        misc::ViewportManager *activeViewport = nullptr;
        if (m_AppState != nullptr) {
            for (auto viewport : m_AppState->viewportManagers) {
                if (viewport->IsActive()) {
                    activeViewport = viewport;
                    break;
                }
            }
        }

        m_DrawSettings.m_BrushPositionX = m_DrawSettings.m_BrushPositionY = -1000.0f;
        bool showBrush                                                    = false;
        if (activeViewport) {
            const auto position             = activeViewport->GetPositionOnTerrain();
            m_DrawSettings.m_BrushPositionX = position.x;
            m_DrawSettings.m_BrushPositionY = position.y;

            if (m_IsEditing) {
                showBrush            = true;
                const bool shiftHeld = ImGui::IsKeyDown(ImGuiKey_LeftShift) ||
                                       ImGui::IsKeyDown(ImGuiKey_RightShift);
                const bool brushSizeShortcut     = ImGui::IsKeyDown(ImGuiKey_R);
                const bool brushStrengthShortcut = ImGui::IsKeyDown(ImGuiKey_S);
                const bool brushFalloffShortcut  = ImGui::IsKeyDown(ImGuiKey_F);
                if (shiftHeld) {
                    if (brushSizeShortcut) {
                        activeViewport->SetControlEnabled(false);
                        s_Brush.size = glm::clamp(s_Brush.size + ImGui::GetIO().MouseWheel * 0.2f * (s_Brush.size + 0.01f), 0.005f, 2.0f);
                    } else if (brushStrengthShortcut) {
                        activeViewport->SetControlEnabled(false);
                        s_Brush.strength = glm::clamp(s_Brush.strength + ImGui::GetIO().MouseWheel * 0.01f, 0.0f, 1.0f);
                    } else if (brushFalloffShortcut) {
                        activeViewport->SetControlEnabled(false);
                        s_Brush.falloff = glm::clamp(s_Brush.falloff + ImGui::GetIO().MouseWheel * 0.05f, 0.0f, 1.0f);
                    }

                    if (m_AllowNegativeValues && !brushSizeShortcut && !brushStrengthShortcut &&
                        !brushFalloffShortcut) {
                        if (m_DrawSettings.m_BrushMode != 2) {
                            m_PreviousBrushMode = m_DrawSettings.m_BrushMode;
                        }
                        m_DrawSettings.m_BrushMode = 2;
                    }
                } else if (ImGui::IsKeyDown(ImGuiKey_LeftCtrl)) {
                    if (m_DrawSettings.m_BrushMode != 1) {
                        m_PreviousBrushMode = m_DrawSettings.m_BrushMode;
                    }
                    m_DrawSettings.m_BrushMode = 1;
                } else {
                    m_DrawSettings.m_BrushMode = m_PreviousBrushMode;
                }
                changed |= ApplyDrawing(resolution);
            }
        }

        UpdateViewportOverlay(maskTexture, showBrush, m_IsEditing || (showViewportMask && m_PreviewVisible));

        changed |= std::exchange(m_RequireUpdation, false);
        return changed;
    }

    bool MaskTool::HideViewportOverlay(GeneratorTexture *maskTexture)
    {
        const bool hadActiveStroke = m_HasActiveStroke;
        StopEditing();
        UpdateViewportOverlay(maskTexture, false, false);
        return hadActiveStroke;
    }

    MaskTool::State MaskTool::GetState() const
    {
        State state{};
        state.strokes = m_Strokes;
        if (m_HasActiveStroke) {
            state.activeStroke = m_ActiveStroke;
        }
        return state;
    }

    bool MaskTool::BeginStroke(MaskStroke stroke)
    {
        if (m_HasActiveStroke || stroke.points.size() != 1 ||
            !IsValidStrokePoint(stroke.points.front()) ||
            !std::isfinite(stroke.size) || stroke.size < 0.005f || stroke.size > 2.0f ||
            !std::isfinite(stroke.strength) || stroke.strength < 0.0f || stroke.strength > 1.0f ||
            !std::isfinite(stroke.falloff) || stroke.falloff < 0.0f || stroke.falloff > 1.0f ||
            !IsValidStrokeMode(stroke.mode, m_AllowNegativeValues)) {
            return false;
        }

        m_ActiveStroke    = std::move(stroke);
        m_HasActiveStroke = true;
        m_RequireUpdation = true;
        return true;
    }

    bool MaskTool::AppendStrokePoints(const std::vector<glm::vec2> &points)
    {
        if (!m_HasActiveStroke || points.empty()) {
            return false;
        }
        if (!std::all_of(points.begin(), points.end(), IsValidStrokePoint)) {
            return false;
        }

        m_ActiveStroke.points.insert(m_ActiveStroke.points.end(), points.begin(), points.end());
        m_RequireUpdation = true;
        return true;
    }

    bool MaskTool::FinishStroke()
    {
        if (!m_HasActiveStroke) {
            return false;
        }

        FinishActiveStroke();
        return true;
    }

    bool MaskTool::ClearStrokes()
    {
        if (m_Strokes.empty() && !m_HasActiveStroke) {
            return false;
        }

        m_Strokes.clear();
        m_ActiveStroke    = MaskStroke{};
        m_HasActiveStroke = false;
        m_RequireUpdation = true;
        return true;
    }

} // namespace tf3d::generators
