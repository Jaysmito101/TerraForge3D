#include "Generators/Filters/BiomeFilter.h"

#include "Data/ApplicationState.h"
#include "Data/ResourceManager.h"
#include "UI/ImGuiComponents.h"
#include "Utils/Utils.h"

#include <cmath>

namespace tf3d::generators
{

    BiomeFilter::BiomeFilter(tf3d::data::ApplicationState *appState,
                             std::shared_ptr<BiomeFilterDefinition> definition)
        : m_AppState(appState),
          m_Definition(std::move(definition)),
          m_Inspector(std::make_shared<inspector::CustomInspector>()),
          m_ID(GenerateId(8)),
          m_UIState(true,
                    false,
                    false,
                    1.0f,
                    m_Definition != nullptr ? m_Definition->GetRuntime().defaultMergeMode : BiomeFilterMergeMode::Blend,
                    m_Inspector->Clone(),
                    MaskLayer::State{BaseMaskGenerator::State{}, MaskTool::State{}}),
          m_State(m_UIState)
    {
        if (m_Definition == nullptr) {
            return;
        }

        m_InspectorReady = m_Definition->BuildInspector(*m_Inspector);
        m_MaskLayer      = std::make_shared<MaskLayer>(m_AppState, glm::vec3(1.0f, 0.0f, 0.0f),
                                                       "None");
        if (!m_Definition->GetGuide().empty()) {
            m_GuideLayer = std::make_shared<MaskLayer>(m_AppState, glm::vec3(0.1f, 0.5f, 1.0f), "None");
        }
        PublishState();
    }

    bool BiomeFilter::ShowSettings()
    {
        bool changed = false;
        if (m_Definition != nullptr && (m_Inspector == nullptr || m_Inspector->GetDescription().empty())) {
            if (!m_Definition->GetDescription().empty()) {
                ImGui::TextWrapped("%s", m_Definition->GetDescription().c_str());
            }
        }
        changed |= ImGui::Checkbox("Enabled", &m_UIState.enabled);
        if (m_InspectorReady) {
            changed |= m_Inspector->Render();
        }
        changed |= ImGui::SliderFloat("Strength", &m_UIState.strength, 0.0f, 1.0f);

        static const char *mergeModes[] = {"Override", "Add", "Subtract", "Multiply", "Blend"};
        int mergeMode                   = static_cast<int>(m_UIState.mergeMode);
        if (ShowComboBox("Merge mode", &mergeMode, mergeModes, IM_ARRAYSIZE(mergeModes))) {
            m_UIState.mergeMode = static_cast<BiomeFilterMergeMode>(mergeMode);
            changed             = true;
        }

        if (m_MaskLayer != nullptr) {
            changed |= ShowMasks();
        }

        if (changed) {
            PublishState();
        }
        return changed;
    }

    bool BiomeFilter::ShowMasks()
    {
        if (m_GuideLayer == nullptr) {
            return m_MaskLayer->ShowOptionalSettings(m_UIState.useMask, m_UIState.invertMask);
        }
        if (!ImGui::BeginTabBar("Filter masks")) {
            return false;
        }

        bool changed = false;
        if (ImGui::BeginTabItem("Guide mask")) {
            ImGui::TextWrapped("Controls: %s. Used while the filter runs, so the effect can spread past the mask.",
                               m_Definition->GetGuide().c_str());
            // The viewport shows one mask, so the hidden tab gives it up first.
            changed |= m_MaskLayer->HideViewportOverlay();
            changed |= m_GuideLayer->ShowOptionalSettings(m_UIState.useGuide, m_UIState.invertGuide);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Result mask")) {
            ImGui::TextWrapped("Limits where the finished result shows. Used after the filter runs.");
            changed |= m_GuideLayer->HideViewportOverlay();
            changed |= m_MaskLayer->ShowOptionalSettings(m_UIState.useMask, m_UIState.invertMask);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
        return changed;
    }

    void BiomeFilter::Resize(int size)
    {
        if (m_MaskLayer != nullptr) {
            m_MaskLayer->Resize(size);
        }
        if (m_GuideLayer != nullptr) {
            m_GuideLayer->Resize(size);
        }
    }

    void BiomeFilter::UpdateGeneratedMasks(const State &state,
                                           const GenerationContext *context,
                                           GeneratorData *sourceData)
    {
        if (context == nullptr || sourceData == nullptr) {
            return;
        }
        if (state.useMask && m_MaskLayer != nullptr) {
            m_MaskLayer->Apply(state.mask, context, sourceData);
        }
        if (state.useGuide && m_GuideLayer != nullptr) {
            m_GuideLayer->Apply(state.guide, context, sourceData);
        }
    }

    BiomeFilter::State BiomeFilter::CaptureState() const
    {
        State state  = m_UIState;
        state.values = m_Inspector->Clone();
        if (m_MaskLayer != nullptr) {
            state.mask = m_MaskLayer->GetState().value;
        }
        if (m_GuideLayer != nullptr) {
            state.guide = m_GuideLayer->GetState().value;
        }
        return state;
    }

    void BiomeFilter::PublishState()
    {
        m_UIState = CaptureState();
        m_State.Replace(m_UIState);
    }

    void BiomeFilter::PublishMaskState()
    {
        PublishState();
    }

    BiomeFilter::Snapshot BiomeFilter::GetState() const
    {
        return m_State.Capture();
    }

    bool BiomeFilter::Load(SerializerNode data)
    {
        if (data == nullptr) {
            return false;
        }

        const float strength = data->Get<float>("Strength", m_UIState.strength);
        const int mergeMode  = data->Get<int>("MergeMode", static_cast<int>(m_UIState.mergeMode));
        if (!std::isfinite(strength) || strength < 0.0f || strength > 1.0f || mergeMode < 0 || mergeMode > 4) {
            return false;
        }

        const auto parameters = data->Get<SerializerNode>("Parameters");
        if (parameters != nullptr && m_Definition != nullptr) {
            inspector::CustomInspector candidate;
            if (!m_Definition->BuildInspector(candidate) || !candidate.LoadState(parameters)) {
                return false;
            }
            if (m_Inspector == nullptr || !m_Inspector->LoadState(parameters)) {
                return false;
            }
        }

        m_ID                 = data->Get<std::string>("ID", m_ID);
        m_UIState.enabled    = data->Get<bool>("Enabled", m_UIState.enabled);
        m_UIState.useMask    = data->Get<bool>("UseMask", m_UIState.useMask);
        m_UIState.invertMask = data->Get<bool>("InvertMask", m_UIState.invertMask);
        m_UIState.strength   = strength;
        m_UIState.mergeMode  = static_cast<BiomeFilterMergeMode>(mergeMode);
        if (m_MaskLayer != nullptr) {
            m_MaskLayer->LoadFrom(data);
        }
        if (m_GuideLayer != nullptr) {
            m_UIState.useGuide    = data->Get<bool>("UseGuide", m_UIState.useGuide);
            m_UIState.invertGuide = data->Get<bool>("InvertGuide", m_UIState.invertGuide);
            m_GuideLayer->LoadFrom(data->Get<SerializerNode>("Guide"));
        }
        PublishState();
        return true;
    }

    SerializerNode BiomeFilter::Save() const
    {
        auto node = CreateSerializerNode();
        node->Set("ID", m_ID);
        node->Set("DefinitionID", GetDefinitionID());
        node->Set("Enabled", m_UIState.enabled);
        node->Set("UseMask", m_UIState.useMask);
        node->Set("InvertMask", m_UIState.invertMask);
        node->Set("Strength", m_UIState.strength);
        node->Set("MergeMode", static_cast<int>(m_UIState.mergeMode));
        if (m_Inspector != nullptr) {
            node->Set("Parameters", m_Inspector->SaveState());
        }
        if (m_MaskLayer != nullptr) {
            m_MaskLayer->SaveTo(node);
        }
        if (m_GuideLayer != nullptr) {
            auto guide = CreateSerializerNode();
            m_GuideLayer->SaveTo(guide);
            node->Set("UseGuide", m_UIState.useGuide);
            node->Set("InvertGuide", m_UIState.invertGuide);
            node->Set("Guide", guide);
        }
        return node;
    }

} // namespace tf3d::generators
