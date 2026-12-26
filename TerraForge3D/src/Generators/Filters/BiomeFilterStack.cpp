#include "Generators/Filters/BiomeFilterStack.h"

#include "Data/ApplicationState.h"
#include "Inspector/CustomInspector.h"
#include "Utils/Utils.h"

#include <algorithm>

namespace tf3d::generators
{

    BiomeFilterStack::BiomeFilterStack(ApplicationState *appState)
        : m_AppState(appState)
    {
        m_Catalog    = std::make_shared<BiomeFilterCatalog>(m_AppState);
        m_ResultA    = std::make_shared<GeneratorData>();
        m_ResultB    = std::make_shared<GeneratorData>();
        m_Statistics = std::make_shared<GeneratorDataStatistics>(m_AppState);
        m_Runner     = std::make_shared<FilterRunner>(m_AppState);
    }

    void BiomeFilterStack::Resize(size_t dataSize, int resolution)
    {
        m_DataSize   = dataSize;
        m_Resolution = glm::max(resolution, 1);
        m_ResultA->Resize(dataSize);
        m_ResultB->Resize(dataSize);
        for (const auto &filter : m_Filters) {
            filter->Resize(m_Resolution);
        }
    }

    int BiomeFilterStack::AddFilter(const std::shared_ptr<BiomeFilterDefinition> &definition)
    {
        if (definition == nullptr)
            return -1;
        m_Filters.push_back(std::make_shared<BiomeFilter>(m_AppState, definition));
        m_Filters.back()->Resize(m_Resolution);
        PublishState();
        return static_cast<int>(m_Filters.size()) - 1;
    }

    bool BiomeFilterStack::RemoveFilter(int filterIndex)
    {
        if (filterIndex < 0 || filterIndex >= static_cast<int>(m_Filters.size()))
            return false;
        m_Filters.erase(m_Filters.begin() + filterIndex);
        PublishState();
        return true;
    }

    std::shared_ptr<BiomeFilter> BiomeFilterStack::FindFilter(std::string_view filterId) const
    {
        const auto filter = std::find_if(m_Filters.begin(), m_Filters.end(), [filterId](const auto &candidate) {
            return candidate != nullptr && candidate->GetID() == filterId;
        });
        return filter != m_Filters.end() ? *filter : nullptr;
    }

    bool BiomeFilterStack::PublishFilterMaskState(std::string_view filterId)
    {
        const auto filter = FindFilter(filterId);
        if (filter == nullptr) {
            return false;
        }
        filter->PublishMaskState();
        PublishState();
        return true;
    }

    bool BiomeFilterStack::ReorderFilter(std::string_view filterId, int targetIndex)
    {
        if (targetIndex < 0 || targetIndex >= static_cast<int>(m_Filters.size())) {
            return false;
        }

        const auto filter = std::find_if(m_Filters.begin(), m_Filters.end(), [filterId](const auto &candidate) {
            return candidate != nullptr && candidate->GetID() == filterId;
        });
        if (filter == m_Filters.end()) {
            return false;
        }

        const int sourceIndex = static_cast<int>(std::distance(m_Filters.begin(), filter));
        if (sourceIndex == targetIndex) {
            return true;
        }

        auto selected = std::move(*filter);
        m_Filters.erase(filter);
        m_Filters.insert(m_Filters.begin() + targetIndex, std::move(selected));
        PublishState();
        return true;
    }

    bool BiomeFilterStack::LoadFilter(std::string_view filterId, const SerializerNode &settings)
    {
        const auto filter = FindFilter(filterId);
        if (filter == nullptr || !filter->Load(settings)) {
            return false;
        }
        PublishState();
        return true;
    }

    bool BiomeFilterStack::ShowSettings(int filterIndex)
    {
        if (filterIndex < 0 || filterIndex >= static_cast<int>(m_Filters.size()))
            return false;
        ImGui::PushID(m_Filters[filterIndex]->GetID().c_str());
        const bool changed = m_Filters[filterIndex]->ShowSettings();
        ImGui::PopID();
        if (changed) {
            PublishState();
        }
        return changed;
    }

    void BiomeFilterStack::ComputeFieldStatistics(const RuntimeState &runtime,
                                                  const BiomeFilter &filter, const BiomeFilter::State &state,
                                                  const GenerationContext &context,
                                                  GeneratorData *input)
    {
        float requestedPercentile = -1.0f;
        if (filter.NeedsHistogram()) {
            const std::string percentileParameter = filter.GetRequestedPercentileParameter();
            if (!percentileParameter.empty() && state.values.GetDataStore().Contains(percentileParameter)) {
                requestedPercentile = state.values.GetDataStore().At(percentileParameter).Get(-1.0f);
            }
        }
        runtime.statistics->Compute(input,
                                    context.tileResolution,
                                    runtime.statisticsSampleStride,
                                    filter.NeedsHistogram(),
                                    requestedPercentile,
                                    context.gpuWorkgroupSize);
    }

    void BiomeFilterStack::RunFilter(const RuntimeState &runtime,
                                     const BiomeFilter &filter, const BiomeFilter::State &state,
                                     const GenerationContext &context,
                                     GeneratorData *input,
                                     GeneratorData *output)
    {
        if (!context.IsCurrent()) {
            return;
        }
        if (state.strength <= 0.0f) {
            input->CopyTo(output);
            return;
        }
        if (filter.NeedsFieldStatistics()) {
            ComputeFieldStatistics(runtime, filter, state, context, input);
        }
        runtime.runner->Run({filter, state, context, runtime.statistics.get(), input, output});
    }

    void BiomeFilterStack::Load(SerializerNode data)
    {
        if (data == nullptr) {
            return;
        }
        m_Filters.clear();
        for (const auto &filterNode : data->Get<std::vector<SerializerNode>>("Filters")) {
            auto definition = m_Catalog->FindByID(filterNode->Get<std::string>("DefinitionID"));
            const int index = AddFilter(definition);
            if (index >= 0) {
                m_Filters[index]->Load(filterNode);
            }
        }
        PublishState();
    }

    SerializerNode BiomeFilterStack::Save() const
    {
        auto node = CreateSerializerNode();
        std::vector<SerializerNode> filters;
        filters.reserve(m_Filters.size());
        for (const auto &filter : m_Filters)
            filters.push_back(filter->Save());
        node->Set("Filters", filters);
        return node;
    }

    BiomeFilterStack::State BiomeFilterStack::CaptureState() const
    {
        State state;
        state.filters.reserve(m_Filters.size());
        for (const auto &filter : m_Filters) {
            if (filter != nullptr) {
                state.filters.push_back(filter->GetState().value);
            }
        }
        return state;
    }

    void BiomeFilterStack::PublishState()
    {
        m_State.Replace(CaptureState());
    }

    BiomeFilterStack::Snapshot BiomeFilterStack::GetState() const
    {
        auto snapshot                   = m_State.Capture();
        auto runtime                    = std::make_shared<RuntimeState>();
        runtime->resultA                = m_ResultA;
        runtime->resultB                = m_ResultB;
        runtime->statistics             = m_Statistics;
        runtime->runner                 = m_Runner;
        runtime->statisticsSampleStride = m_StatisticsSampleStride;
        runtime->filters.reserve(m_Filters.size());
        for (const auto &filter : m_Filters) {
            if (filter != nullptr) {
                runtime->filters.push_back(filter);
            }
        }

        Snapshot result;
        result.value    = std::move(snapshot.value);
        result.revision = snapshot.revision;
        result.runtime  = std::move(runtime);
        return result;
    }

    void BiomeFilterStack::Update(const Snapshot *state,
                                  const GenerationContext *context,
                                  GeneratorData *baseResult)
    {
        if (state == nullptr || context == nullptr || baseResult == nullptr ||
            state->runtime == nullptr || state->value.filters.empty()) {
            if (state != nullptr) {
                m_Runner->ReleaseUnusedStorage();
                m_State.MarkProcessed(state->revision);
            }
            return;
        }

        const auto &runtime    = *state->runtime;
        GeneratorData *current = baseResult;
        GeneratorData *next    = runtime.resultA.get();
        if (next == nullptr || runtime.resultB == nullptr) {
            m_State.MarkProcessed(state->revision);
            return;
        }
        bool applied             = false;
        const size_t filterCount = std::min(state->value.filters.size(), runtime.filters.size());
        for (size_t filterIndex = 0; filterIndex < filterCount; filterIndex++) {
            if (!context->IsCurrent()) {
                return;
            }
            const auto &filter      = runtime.filters[filterIndex];
            const auto &filterState = state->value.filters[filterIndex];
            if (filter == nullptr || !filterState.enabled) {
                continue;
            }
            filter->UpdateGeneratedMasks(filterState, context, current);
            if (!context->IsCurrent()) {
                return;
            }
            RunFilter(runtime, *filter, filterState, *context, current, next);
            if (!context->IsCurrent()) {
                return;
            }
            current = next;
            next    = current == runtime.resultA.get() ? runtime.resultB.get() : runtime.resultA.get();
            applied = true;
        }

        runtime.runner->ReleaseUnusedStorage();
        if (applied && current != baseResult) {
            glMemoryBarrier(GL_ALL_BARRIER_BITS);
            current->CopyTo(baseResult);
        }
        m_State.MarkProcessed(state->revision);
    }

} // namespace tf3d::generators
