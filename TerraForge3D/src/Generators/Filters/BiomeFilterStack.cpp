#include "Generators/Filters/BiomeFilterStack.h"

#include "Data/ApplicationState.h"
#include "Data/ResourceManager.h"
#include "Inspector/CustomInspector.h"
#include "Utils/Utils.h"

#include <algorithm>
#include <unordered_map>

namespace tf3d::generators
{

    BiomeFilterStack::BiomeFilterStack(ApplicationState *appState)
        : m_AppState(appState)
    {
        m_Catalog     = std::make_shared<BiomeFilterCatalog>(m_AppState);
        m_ResultA     = std::make_shared<GeneratorData>();
        m_ResultB     = std::make_shared<GeneratorData>();
        m_Statistics  = std::make_shared<GeneratorDataStatistics>(m_AppState);
        m_FieldSolver = std::make_shared<BiomeFilterFieldSolver>(m_AppState);
    }

    void BiomeFilterStack::Resize(size_t dataSize, int resolution)
    {
        m_DataSize   = dataSize;
        m_Resolution = glm::max(resolution, 1);
        for (const auto &temp : m_TempBuffers) {
            temp->Resize(dataSize);
        }
        m_ResultA->Resize(dataSize);
        m_ResultB->Resize(dataSize);
        for (const auto &filter : m_Filters) {
            filter->Resize(m_Resolution);
        }
    }

    void BiomeFilterStack::EnsureTempBufferCount(size_t count)
    {
        while (m_TempBuffers.size() < count) {
            auto buffer = std::make_shared<GeneratorData>();
            buffer->Resize(m_DataSize);
            m_TempBuffers.push_back(std::move(buffer));
        }
    }

    int BiomeFilterStack::AddFilter(const std::shared_ptr<BiomeFilterDefinition> &definition)
    {
        if (definition == nullptr)
            return -1;
        m_Filters.push_back(std::make_shared<BiomeFilter>(m_AppState, definition));
        m_Filters.back()->Resize(m_Resolution);
        const auto &resources = definition->GetRuntime().resources;
        if (resources.is_object()) {
            const auto tempDescription = resources.value("Temps", nlohmann::json::array());
            if (tempDescription.is_array()) {
                EnsureTempBufferCount(tempDescription.size());
            }
        }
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

    namespace
    {
        void SetUniformFromParameter(base::ComputeShader *shader, const std::string &uniformName,
                                     const inspector::CustomInspectorValue &value,
                                     const inspector::CustomInspectorValue::ConstStoreView &stored,
                                     int &textureSlot,
                                     const nlohmann::json *binding = nullptr)
        {
            inspector::CustomInspectorShaderOptions options;
            options.textureSlot = &textureSlot;
            options.bindCurve   = value.GetType() == inspector::CustomInspectorValueType::Curve;
            if (binding != nullptr && binding->is_object()) {
                options.presenceUniform = binding->value("PresenceUniform", "");
                if (binding->contains("PointCountUniform")) {
                    options.pointCountUniform = binding->value("PointCountUniform", "");
                }
            }
            inspector::CustomInspector::ApplyToShader(*shader, value, stored, uniformName, options);
        }

        void SetUniformFromJson(base::ComputeShader *shader, const std::string &uniformName,
                                const nlohmann::json &binding, int &textureSlot)
        {
            const nlohmann::json *value = &binding;
            std::string type;
            if (binding.is_object()) {
                type = binding.value("Type", "");
                if (binding.contains("Value"))
                    value = &binding["Value"];
                else if (binding.contains("Constant"))
                    value = &binding["Constant"];
                else
                    return;
            }

            if (type == "Bool" || (type.empty() && value->is_boolean())) {
                shader->SetUniform1i(uniformName, value->get<bool>() ? 1 : 0);
            } else if (type == "Int" || (type.empty() && value->is_number_integer())) {
                shader->SetUniform1i(uniformName, value->get<int>());
            } else if (type == "Float" || (type.empty() && value->is_number())) {
                shader->SetUniform1f(uniformName, value->get<float>());
            } else if ((type == "Vector2" || (type.empty() && value->is_array() && value->size() == 2)) && value->is_array()) {
                shader->SetUniform2f(uniformName, value->at(0).get<float>(), value->at(1).get<float>());
            } else if ((type == "Vector3" || (type.empty() && value->is_array() && value->size() == 3)) && value->is_array()) {
                shader->SetUniform3f(uniformName, value->at(0).get<float>(), value->at(1).get<float>(), value->at(2).get<float>());
            } else if ((type == "Vector4" || (type.empty() && value->is_array() && value->size() == 4)) && value->is_array()) {
                shader->SetUniform4f(uniformName, value->at(0).get<float>(), value->at(1).get<float>(), value->at(2).get<float>(), value->at(3).get<float>());
            } else if (type == "Texture") {
                (void)textureSlot;
            }
        }
    } // namespace

    void BiomeFilterStack::SetPassUniforms(const BiomeFilter &filter,
                                           const BiomeFilter::State &state,
                                           base::ComputeShader *shader,
                                           const nlohmann::json &bindings)
    {
        if (!bindings.is_object()) {
            return;
        }
        int textureSlot = 4;
        for (const auto &[uniformName, binding] : bindings.items()) {
            if (binding.is_object() && binding.contains("Parameter")) {
                const std::string parameterName = binding["Parameter"].get<std::string>();
                const auto *parameter           = filter.FindParameterMetadata(parameterName);
                if (parameter != nullptr) {
                    SetUniformFromParameter(shader, uniformName, *parameter,
                                            state.values.GetDataStore().At(parameterName), textureSlot, &binding);
                }
                continue;
            }
            SetUniformFromJson(shader, uniformName, binding, textureSlot);
        }
    }

    void BiomeFilterStack::BindFieldStatistics(GeneratorDataStatistics *statistics,
                                               const BiomeFilter &filter,
                                               base::ComputeShader *shader)
    {
        if (shader == nullptr || statistics == nullptr || !filter.NeedsFieldStatistics())
            return;
        statistics->Bind(FieldStatisticsBinding);
        shader->SetUniform1i("u_HasFieldHistogram", filter.NeedsHistogram() ? 1 : 0);
    }

    void BiomeFilterStack::RunPhase(GeneratorDataStatistics *statistics,
                                    const BiomeFilter &filter, const BiomeFilter::State &state,
                                    const GenerationContext &context,
                                    const nlohmann::json &pass,
                                    GeneratorData *input, GeneratorData *output, GeneratorData *reference)
    {
        const std::string phase = pass.value("Phase", "");
        auto *shader            = filter.GetPhaseShader(m_AppState, phase);
        if (shader == nullptr)
            return;
        input->Bind(0);
        if (reference != nullptr)
            reference->Bind(1);
        output->Bind(2);
        shader->Bind();
        shader->SetUniform1i("u_Resolution", context.tileResolution);
        BindFieldStatistics(statistics, filter, shader);
        SetPassUniforms(filter, state, shader, pass.value("Uniforms", nlohmann::json::object()));
        const auto workgroupSize = std::max(context.gpuWorkgroupSize, 1);
        const auto resolution    = context.tileResolution;
        const auto dispatchSize  = (resolution + workgroupSize - 1) / workgroupSize;
        shader->Dispatch(dispatchSize, dispatchSize, 1);
        shader->SetMemoryBarrier();
    }

    void BiomeFilterStack::RunMergePhase(GeneratorDataStatistics *statistics,
                                         const BiomeFilter &filter, const BiomeFilter::State &state,
                                         const GenerationContext &context,
                                         const nlohmann::json &merge,
                                         GeneratorData *input, GeneratorData *operation, GeneratorData *output)
    {
        const std::string phase = merge.value("Phase", "");
        auto *shader            = filter.GetPhaseShader(m_AppState, phase);
        if (shader == nullptr)
            return;
        input->Bind(0);
        operation->Bind(1);
        output->Bind(2);
        shader->Bind();
        shader->SetUniform1i("u_Resolution", context.tileResolution);
        BindFieldStatistics(statistics, filter, shader);
        shader->SetUniform1f("u_Strength", state.strength);
        shader->SetUniform1i("u_MergeMode", static_cast<int>(state.mergeMode));
        shader->SetUniform1i("u_UseMask", state.useMask ? 1 : 0);
        shader->SetUniform1i("u_InvertMask", state.invertMask ? 1 : 0);
        SetPassUniforms(filter, state, shader, merge.value("Uniforms", nlohmann::json::object()));
        if (state.useMask) {
            if (auto *maskTexture = filter.GetMaskTexture(); maskTexture != nullptr) {
                maskTexture->Bind(3);
                shader->SetUniform1i("u_MaskTexture", 3);
            }
        }
        const auto workgroupSize = std::max(context.gpuWorkgroupSize, 1);
        const auto resolution    = context.tileResolution;
        const auto dispatchSize  = (resolution + workgroupSize - 1) / workgroupSize;
        shader->Dispatch(dispatchSize, dispatchSize, 1);
        shader->SetMemoryBarrier();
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

    void BiomeFilterStack::RunFieldSolver(const RuntimeState &runtime,
                                          const BiomeFilter &filter, const BiomeFilter::State &state,
                                          const GenerationContext &context,
                                          GeneratorData *input, GeneratorData *output)
    {
        if (state.strength <= 0.0f) {
            input->CopyTo(output);
            return;
        }
        if (runtime.fieldSolver == nullptr || runtime.statistics == nullptr || runtime.tempBuffers.empty() ||
            !filter.NeedsFieldStatistics()) {
            TF3D_LOG_ERROR("Filter '{}' needs one temporary field and min/max statistics to run the field solver.", filter.GetName());
            input->CopyTo(output);
            return;
        }

        ComputeFieldStatistics(runtime, filter, state, context, input);

        GeneratorData *operation = runtime.tempBuffers.front().get();
        const auto result        = runtime.fieldSolver->Run({
            filter,
            state,
            context,
            runtime.statistics.get(),
            FieldStatisticsBinding,
            input,
            operation,
            [&](base::ComputeShader *shader, const nlohmann::json &bindings) {
                SetPassUniforms(filter, state, shader, bindings);
            },
        });
        if (result == BiomeFilterFieldSolver::Result::Cancelled) {
            return;
        }
        if (result == BiomeFilterFieldSolver::Result::Failed) {
            input->CopyTo(output);
            return;
        }
        RunMergePhase(runtime.statistics.get(), filter, state, context,
                      nlohmann::json{{"Phase", "Merge"}}, input, operation, output);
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

        if (filter.GetImplementation() == BiomeFilterImplementation::FieldSolver) {
            RunFieldSolver(runtime, filter, state, context, input, output);
            return;
        }

        const auto &definitionRuntime = filter.GetDefinition()->GetRuntime();
        const auto &execution         = definitionRuntime.execution;
        std::vector<nlohmann::json> passes;
        if (execution.contains("Passes") && execution["Passes"].is_array()) {
            for (const auto &pass : execution["Passes"]) {
                if (pass.is_object())
                    passes.push_back(pass);
            }
        }
        std::vector<nlohmann::json> postPasses;
        if (execution.contains("PostPasses") && execution["PostPasses"].is_array()) {
            for (const auto &pass : execution["PostPasses"]) {
                if (pass.is_object())
                    postPasses.push_back(pass);
            }
        }
        nlohmann::json merge = execution.value("Merge", nlohmann::json::object());
        if (passes.empty() || !merge.is_object() || merge.value("Phase", "").empty()) {
            TF3D_LOG_ERROR("Filter '{}' has an incomplete phase execution description.", filter.GetName());
            input->CopyTo(output);
            return;
        }

        std::unordered_map<std::string, GeneratorData *> resources;
        resources.emplace("Current", input);
        resources.emplace("Next", output);
        resources.emplace("Output", output);

        const auto resourcesDescription = definitionRuntime.resources;
        if (!resourcesDescription.is_object()) {
            TF3D_LOG_ERROR("Filter '{}' has an invalid Resources object.", filter.GetName());
            input->CopyTo(output);
            return;
        }
        const auto tempDescription = resourcesDescription.value("Temps", nlohmann::json::array());
        if (!tempDescription.is_array()) {
            TF3D_LOG_ERROR("Filter '{}' has an invalid Resources.Temps declaration.", filter.GetName());
            input->CopyTo(output);
            return;
        }

        if (tempDescription.size() > runtime.tempBuffers.size()) {
            TF3D_LOG_ERROR("Filter '{}' has no captured storage for its temporary resources.", filter.GetName());
            input->CopyTo(output);
            return;
        }
        for (size_t tempIndex = 0; tempIndex < tempDescription.size(); tempIndex++) {
            const auto &declaration = tempDescription.at(tempIndex);
            if (!declaration.is_object()) {
                TF3D_LOG_ERROR("Filter '{}' has a non-object temporary resource declaration.", filter.GetName());
                input->CopyTo(output);
                return;
            }
            const std::string name = declaration.value("Name", "");
            const std::string type = declaration.value("Type", "Field");
            if (name.empty() || type != "Field" || resources.find(name) != resources.end()) {
                TF3D_LOG_ERROR("Filter '{}' has an invalid or duplicate temporary resource '{}'.", filter.GetName(), name);
                input->CopyTo(output);
                return;
            }
            resources.emplace(name, runtime.tempBuffers[tempIndex].get());
        }

        const bool pingPongIterations = execution.value("IterationMode", "") == "PingPong";
        std::vector<GeneratorData *> iterationBuffers;
        if (pingPongIterations) {
            const auto bufferNames = execution.value("IterationBuffers", nlohmann::json::array());
            if (!bufferNames.is_array() || bufferNames.size() < 2) {
                TF3D_LOG_ERROR("Filter '{}' has an incomplete PingPong iteration buffer declaration.", filter.GetName());
                input->CopyTo(output);
                return;
            }

            for (size_t bufferIndex = 0; bufferIndex < 2; bufferIndex++) {
                if (!bufferNames[bufferIndex].is_string()) {
                    TF3D_LOG_ERROR("Filter '{}' has an invalid PingPong iteration buffer name.", filter.GetName());
                    input->CopyTo(output);
                    return;
                }
                const auto resource = resources.find(bufferNames[bufferIndex].get<std::string>());
                if (resource == resources.end() || resource->second == nullptr) {
                    TF3D_LOG_ERROR("Filter '{}' references an unknown PingPong iteration buffer '{}'.", filter.GetName(), bufferNames[bufferIndex].get<std::string>());
                    input->CopyTo(output);
                    return;
                }
                iterationBuffers.push_back(resource->second);
            }
            if (iterationBuffers[0] == iterationBuffers[1]) {
                TF3D_LOG_ERROR("Filter '{}' uses the same resource for both PingPong iteration buffers.", filter.GetName());
                input->CopyTo(output);
                return;
            }
            if (resources.find("IterationResult") != resources.end()) {
                TF3D_LOG_ERROR("Filter '{}' reserves the resource name 'IterationResult'.", filter.GetName());
                input->CopyTo(output);
                return;
            }
            resources.emplace("IterationResult", nullptr);
        }

        const std::string iterationsParameter = execution.value("IterationsParameter", "");
        const int iterations                  = glm::clamp(iterationsParameter.empty() ? 1 : state.values.Root().Get(iterationsParameter, 1), 0, 64);
        if (iterations == 0 || state.strength <= 0.0f) {
            input->CopyTo(output);
            return;
        }
        const auto validatePass = [&](const nlohmann::json &pass, const char *passGroup) {
            if (!pass.is_object()) {
                TF3D_LOG_ERROR("Filter '{}' has a non-object {} pass.", filter.GetName(), passGroup);
                return false;
            }
            const std::string phase = pass.value("Phase", "");
            if (phase.empty()) {
                TF3D_LOG_ERROR("Filter '{}' has a {} pass without a phase.", filter.GetName(), passGroup);
                return false;
            }
            if (filter.GetPhaseShader(m_AppState, phase) == nullptr) {
                TF3D_LOG_ERROR("Filter '{}' is missing {} phase '{}'.", filter.GetName(), passGroup, phase);
                return false;
            }
            const std::string inputName  = pass.value("Input", "");
            const std::string outputName = pass.value("Output", "");
            if (inputName.empty() || outputName.empty() || resources.find(inputName) == resources.end() || resources.find(outputName) == resources.end()) {
                TF3D_LOG_ERROR("Filter '{}' has a {} pass with an unknown or missing Input/Output resource.", filter.GetName(), passGroup);
                return false;
            }
            const std::string referenceName = pass.value("Reference", "");
            if (!referenceName.empty() && resources.find(referenceName) == resources.end()) {
                TF3D_LOG_ERROR("Filter '{}' has a {} pass with an unknown Reference resource '{}'.", filter.GetName(), passGroup, referenceName);
                return false;
            }
            return true;
        };

        for (const auto &pass : passes) {
            if (!validatePass(pass, "operation")) {
                input->CopyTo(output);
                return;
            }
        }
        for (const auto &pass : postPasses) {
            if (!validatePass(pass, "post-operation")) {
                input->CopyTo(output);
                return;
            }
        }
        const nlohmann::json setup = execution.value("Setup", nlohmann::json::object());
        if (pingPongIterations && !setup.empty()) {
            if (!setup.is_object()) {
                TF3D_LOG_ERROR("Filter '{}' has an invalid PingPong setup phase.", filter.GetName());
                input->CopyTo(output);
                return;
            }
            const std::string setupPhase = setup.value("Phase", "");
            if (setupPhase.empty() || filter.GetPhaseShader(m_AppState, setupPhase) == nullptr) {
                TF3D_LOG_ERROR("Filter '{}' is missing its PingPong setup phase '{}'.", filter.GetName(), setupPhase);
                input->CopyTo(output);
                return;
            }
            if (!validatePass(setup, "setup")) {
                TF3D_LOG_ERROR("Filter '{}' has an invalid PingPong setup resource declaration.", filter.GetName());
                input->CopyTo(output);
                return;
            }
        }
        if (pingPongIterations && passes.size() != 1) {
            TF3D_LOG_ERROR("Filter '{}' PingPong execution supports exactly one iterative pass.", filter.GetName());
            input->CopyTo(output);
            return;
        }
        if (!pingPongIterations && !iterationsParameter.empty() &&
            resources.at(passes.front().value("Output", "")) == resources.at(passes.back().value("Output", ""))) {
            TF3D_LOG_ERROR("Filter '{}' repeats passes that start and end on the same resource; use PingPong instead.", filter.GetName());
            input->CopyTo(output);
            return;
        }
        if (filter.GetPhaseShader(m_AppState, merge.value("Phase", "")) == nullptr) {
            TF3D_LOG_ERROR("Filter '{}' is missing merge phase '{}'.", filter.GetName(), merge.value("Phase", ""));
            input->CopyTo(output);
            return;
        }
        const std::string mergeInputName     = merge.value("Input", "");
        const std::string mergeOperationName = merge.value("Operation", "");
        const std::string mergeOutputName    = merge.value("Output", "");
        if (mergeInputName.empty() || mergeOperationName.empty() || mergeOutputName.empty() || resources.find(mergeInputName) == resources.end() || resources.find(mergeOperationName) == resources.end() || resources.find(mergeOutputName) == resources.end() || resources.at(mergeOutputName) != output || resources.at(mergeOperationName) == output || (!pingPongIterations && resources.at(mergeOperationName) == nullptr)) {
            TF3D_LOG_ERROR("Filter '{}' has a merge with an unknown or missing Input/Operation/Output resource.", filter.GetName());
            input->CopyTo(output);
            return;
        }

        const auto runPass = [&](const nlohmann::json &pass, GeneratorData *passInput, GeneratorData *passOutput,
                                 GeneratorData *fallbackReference) {
            if (passInput == nullptr || passOutput == nullptr) {
                TF3D_LOG_ERROR("Filter '{}' references an uninitialized pass resource.", filter.GetName());
                return false;
            }

            GeneratorData *reference        = fallbackReference;
            const std::string referenceName = pass.value("Reference", "");
            if (!referenceName.empty()) {
                const auto referenceResource = resources.find(referenceName);
                if (referenceResource == resources.end() || referenceResource->second == nullptr) {
                    TF3D_LOG_ERROR("Filter '{}' references an uninitialized Reference resource '{}'.", filter.GetName(), referenceName);
                    return false;
                }
                reference = referenceResource->second;
            }
            RunPhase(runtime.statistics.get(), filter, state, context, pass, passInput, passOutput, reference);
            return true;
        };
        const auto runDeclaredPass = [&](const nlohmann::json &pass, GeneratorData *fallbackReference) {
            return runPass(pass, resources.at(pass.value("Input", "")), resources.at(pass.value("Output", "")), fallbackReference);
        };

        if (filter.NeedsFieldStatistics() && runtime.statistics != nullptr) {
            if (!context.IsCurrent()) {
                return;
            }

            ComputeFieldStatistics(runtime, filter, state, context, input);
            if (!context.IsCurrent()) {
                return;
            }
        }

        if (pingPongIterations) {
            GeneratorData *iterationInput  = input;
            GeneratorData *iterationOutput = iterationBuffers[0];
            if (!setup.empty()) {
                if (!context.IsCurrent()) {
                    return;
                }
                const bool setupRan = runDeclaredPass(setup, nullptr);
                if (!context.IsCurrent()) {
                    return;
                }
                if (!setupRan) {
                    input->CopyTo(output);
                    return;
                }
                const std::string setupOutputName = setup.value("Output", "");
                iterationInput                    = resources.at(setupOutputName);
                iterationOutput                   = iterationInput == iterationBuffers[0] ? iterationBuffers[1] : iterationBuffers[0];
            }

            const bool useOriginalInput = execution.value("UseOriginalInput", false);
            for (int iteration = 0; iteration < iterations; iteration++) {
                if (!context.IsCurrent()) {
                    return;
                }
                const auto &pass   = passes.front();
                const bool passRan = runPass(pass, iterationInput, iterationOutput, useOriginalInput ? input : nullptr);
                if (!context.IsCurrent()) {
                    return;
                }
                if (!passRan) {
                    input->CopyTo(output);
                    return;
                }
                iterationInput  = iterationOutput;
                iterationOutput = iterationOutput == iterationBuffers[0] ? iterationBuffers[1] : iterationBuffers[0];
            }
            resources["IterationResult"] = iterationInput;
        } else {
            GeneratorData *roundInput = resources.at(passes.front().value("Input", ""));
            for (int iteration = 0; iteration < iterations; iteration++) {
                for (size_t passIndex = 0; passIndex < passes.size(); passIndex++) {
                    if (!context.IsCurrent()) {
                        return;
                    }
                    const auto &pass         = passes[passIndex];
                    GeneratorData *passInput = passIndex == 0 ? roundInput : resources.at(pass.value("Input", ""));
                    const bool passRan       = runPass(pass, passInput, resources.at(pass.value("Output", "")), nullptr);
                    if (!context.IsCurrent()) {
                        return;
                    }
                    if (!passRan) {
                        input->CopyTo(output);
                        return;
                    }
                }
                roundInput = resources.at(passes.back().value("Output", ""));
            }
        }

        for (const auto &pass : postPasses) {
            if (!context.IsCurrent()) {
                return;
            }
            const bool passRan = runDeclaredPass(pass, nullptr);
            if (!context.IsCurrent()) {
                return;
            }
            if (!passRan) {
                input->CopyTo(output);
                return;
            }
        }

        if (!context.IsCurrent()) {
            return;
        }
        if (resources.at(mergeOperationName) == nullptr) {
            TF3D_LOG_ERROR("Filter '{}' produced no merge operation resource '{}'.", filter.GetName(), mergeOperationName);
            input->CopyTo(output);
            return;
        }
        RunMergePhase(runtime.statistics.get(), filter, state, context, merge, resources.at(mergeInputName), resources.at(mergeOperationName),
                      resources.at(mergeOutputName));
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
        runtime->tempBuffers            = m_TempBuffers;
        runtime->resultA                = m_ResultA;
        runtime->resultB                = m_ResultB;
        runtime->statistics             = m_Statistics;
        runtime->fieldSolver            = m_FieldSolver;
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
                m_FieldSolver->ReleaseUnusedStorage();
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
            filter->UpdateGeneratedMask(filterState, context, current);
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

        runtime.fieldSolver->ReleaseUnusedStorage();
        if (applied && current != baseResult) {
            glMemoryBarrier(GL_ALL_BARRIER_BITS);
            current->CopyTo(baseResult);
        }
        m_State.MarkProcessed(state->revision);
    }

} // namespace tf3d::generators
