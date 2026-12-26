#include "Generators/Filters/Execution/FilterRunner.h"

#include "Data/ApplicationState.h"
#include "Data/ResourceManager.h"
#include "Generators/Filters/Execution/FilterDispatchQueue.h"
#include "Generators/Filters/Execution/FilterProgram.h"
#include "Profiler.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <functional>
#include <utility>
#include <vector>

namespace tf3d::generators
{

    namespace
    {
        constexpr int32_t MinResolution     = 16;
        constexpr int32_t MaxRepeats        = 4096;
        constexpr int32_t StatisticsBinding = 4;
        constexpr const char *MergeShader   = "generation/filters/common/merge";

        int32_t GroupCount(int32_t size, int32_t groupSize)
        {
            return (size + groupSize - 1) / groupSize;
        }

        struct Round {
            int32_t step   = 0;
            int32_t repeat = 0;
            int32_t stride = 1;
            bool inLoop    = false;
        };

        class ProgramRun
        {
        public:
            using ShaderLoader = std::function<FilterShader *(const std::string &)>;

            ProgramRun(const FilterRunner::Request &request, FilterTexturePool &pool)
                : m_Request(request),
                  m_Program(request.filter.GetDefinition()->GetRuntime().program),
                  m_Pool(pool),
                  m_Queue(request.context),
                  m_LoopStarted(m_Program.loopCount, false)
            {
                // A resolution of zero, or one above the terrain resolution, works on the terrain grid.
                const int32_t requested = Evaluate(m_Program.resolution);
                m_TerrainResolution     = request.context.tileResolution;
                m_Guide                 = request.state.useGuide ? request.filter.GetGuideTexture() : nullptr;
                m_Resolution            = requested > 0 ? std::min(std::max(requested, MinResolution), m_TerrainResolution) : m_TerrainResolution;
            }

            bool Prepare(const ShaderLoader &loadShader)
            {
                if (m_Request.filter.NeedsFieldStatistics()) {
                    m_Request.statistics->Bind(StatisticsBinding);
                }
                if (!PrepareSteps(m_Program.steps, loadShader)) {
                    return false;
                }

                const GLenum terrainFormat = m_Request.input->GetStorage() == GeneratorDataStorage::R16F ? GL_R16F : GL_R32F;
                m_Fields.resize(static_cast<size_t>(FilterFieldId::FirstDeclared));
                m_Fields[static_cast<size_t>(FilterFieldId::Output)] = {terrainFormat, m_TerrainResolution};
                for (const GLenum format : m_Program.fieldFormats) {
                    auto &field   = m_Fields.emplace_back(Field{format, m_Resolution});
                    field.current = m_Pool.Acquire(format, m_Resolution);
                    field.current->Clear();
                }
                return true;
            }

            bool Run()
            {
                return RunSteps(m_Program.steps, {});
            }

            const base::Texture2DStorage *GetResult() const
            {
                return m_Fields[static_cast<size_t>(FilterFieldId::Output)].current.get();
            }

        private:
            struct Field {
                GLenum format      = GL_NONE;
                int32_t resolution = 0;
                FilterTexturePool::Lease current;
                FilterTexturePool::Lease next;
            };

            Field &GetField(FilterFieldId id)
            {
                return m_Fields[static_cast<size_t>(id)];
            }

            int32_t Evaluate(const FilterNumber &number) const
            {
                if (const auto *parameter = std::get_if<FilterParameter>(&number)) {
                    return m_Request.state.values.Root().Get(parameter->name, 0);
                }
                return std::get<int32_t>(number);
            }

            bool PrepareSteps(const std::vector<FilterStep> &steps, const ShaderLoader &loadShader)
            {
                return std::ranges::all_of(steps, [&](const FilterStep &step) {
                    if (const auto *loop = std::get_if<FilterLoop>(&step.action)) {
                        return PrepareSteps(loop->steps, loadShader);
                    }
                    const auto &pass = std::get<FilterPass>(step.action);
                    auto *shader     = loadShader(pass.shader);
                    if (shader == nullptr) {
                        TF3D_LOG_ERROR("Filter '{}' could not load shader '{}'.", m_Request.filter.GetName(), pass.shader);
                        return false;
                    }
                    m_Shaders[&pass] = shader;
                    SetUniforms(pass, shader->program);
                    return true;
                });
            }

            void SetUniforms(const FilterPass &pass, base::ComputeShader &shader) const
            {
                shader.Bind();
                shader.SetUniform1i("u_Resolution", m_Resolution);
                shader.SetUniform1i("u_TerrainResolution", m_TerrainResolution);
                shader.SetUniform1i("u_HasFieldHistogram", m_Request.filter.NeedsHistogram() ? 1 : 0);
                shader.SetUniform1i("u_UseGuide", m_Guide != nullptr ? 1 : 0);
                shader.SetUniform1i("u_InvertGuide", m_Request.state.invertGuide ? 1 : 0);

                // Reads take the first texture units, so inspector textures start after them.
                pass.uniforms.ApplyToShader(shader, m_Request.state.values.GetDataStore(), static_cast<int>(MaxFilterReads));
            }

            static bool IsDue(const FilterSchedule &schedule, int32_t interval, int32_t round)
            {
                if (schedule.turn == FilterSchedule::Turn::Last) {
                    interval = std::max(interval, 1);
                    return round % interval == interval - 1;
                }
                return round == 0 || (interval > 0 && round % interval == 0);
            }

            bool RunSteps(const std::vector<FilterStep> &steps, const Round &round)
            {
                return std::ranges::all_of(steps, [&](const FilterStep &step) {
                    if (!IsDue(step.schedule, Evaluate(step.schedule.interval), round.repeat)) {
                        return true;
                    }
                    if (const auto *loop = std::get_if<FilterLoop>(&step.action)) {
                        return RunLoop(*loop, round);
                    }
                    return RunPass(std::get<FilterPass>(step.action), round);
                });
            }

            bool RunLoop(const FilterLoop &loop, const Round &outer)
            {
                const bool first          = !m_LoopStarted[loop.index];
                m_LoopStarted[loop.index] = true;

                int32_t stride  = 1;
                int32_t repeats = 0;
                if (const auto *halving = std::get_if<FilterRepeatHalving>(&loop.repeat)) {
                    stride  = std::max(m_Resolution / std::max(Evaluate(halving->divisor), 1), 1);
                    repeats = std::bit_width(static_cast<uint32_t>(stride));
                } else {
                    const auto &count = std::get<FilterRepeatCount>(loop.repeat);
                    repeats           = std::clamp(Evaluate(first ? count.first : count.later), 0, MaxRepeats);

                    // Explicit flow needs a time step proportional to the cell size,
                    // so such models take more steps on finer grids.
                    if (count.stepsPerCountAt512 > 0.0f) {
                        const float steps = count.stepsPerCountAt512 * static_cast<float>(m_Resolution) / 512.0f;
                        repeats *= std::max(static_cast<int32_t>(std::lround(steps)), 1);
                    }
                }

                for (int32_t repeat = 0; repeat < repeats; ++repeat) {
                    const Round round{outer.inLoop ? outer.step : repeat, repeat, std::max(stride >> std::min(repeat, 31), 1), true};
                    if (!RunSteps(loop.steps, round)) {
                        return false;
                    }
                }
                return true;
            }

            bool RunPass(const FilterPass &pass, const Round &round)
            {
                auto &[shader, groupSize] = *m_Shaders.at(&pass);
                if (pass.rebindUniforms) {
                    SetUniforms(pass, shader);
                }
                shader.Bind();
                shader.SetUniform1i("u_Step", round.step);
                shader.SetUniform1i("u_Repeat", round.repeat);
                shader.SetUniform1i("u_Stride", round.stride);

                uint32_t textureUnit = 0;
                for (const auto id : pass.reads) {
                    BindForReading(id, textureUnit++);
                }

                // A field that the pass also reads is written to a second texture and swapped afterwards.
                std::vector<Field *> swapped;
                uint32_t imageUnit = 0;
                for (const auto id : pass.writes) {
                    auto &field      = GetField(id);
                    const bool swaps = field.current != nullptr && std::ranges::find(pass.reads, id) != pass.reads.end();
                    auto &target     = swaps ? field.next : field.current;
                    if (target == nullptr) {
                        target = m_Pool.Acquire(field.format, field.resolution);
                    }
                    target->BindImage(imageUnit++, GL_WRITE_ONLY);
                    if (swaps) {
                        swapped.push_back(&field);
                    }
                }
                for (const auto id : pass.updates) {
                    GetField(id).current->BindImage(imageUnit++, GL_READ_WRITE);
                }

                const int32_t size    = GetField(pass.writes.empty() ? pass.updates.front() : pass.writes.front()).resolution;
                const int32_t groupsY = pass.dispatch == FilterPass::Dispatch::Lines ? 1 : GroupCount(size, groupSize[1]);
                const int64_t texels  = static_cast<int64_t>(size) * size * std::max(Evaluate(pass.cost), 1);
                const bool current    = m_Queue.Dispatch(shader, GroupCount(size, groupSize[0]), groupsY, texels);
                for (auto *field : swapped) {
                    std::swap(field->current, field->next);
                }
                return current;
            }

            void BindForReading(FilterFieldId id, uint32_t textureUnit)
            {
                if (id == FilterFieldId::Guide && m_Guide != nullptr) {
                    m_Guide->Bind(static_cast<int32_t>(textureUnit));
                    return;
                }
                const auto &field = GetField(id);
                if (field.current != nullptr) {
                    field.current->Bind(textureUnit);
                } else {
                    m_Request.input->BindAsTexture(textureUnit);
                }
            }

            const FilterRunner::Request &m_Request;
            const FilterProgram &m_Program;
            FilterTexturePool &m_Pool;
            FilterDispatchQueue m_Queue;
            GeneratorTexture *m_Guide   = nullptr;
            int32_t m_TerrainResolution = 0;
            int32_t m_Resolution        = 0;
            std::vector<Field> m_Fields;
            std::vector<bool> m_LoopStarted;
            std::unordered_map<const FilterPass *, FilterShader *> m_Shaders;
        };
    } // namespace

    FilterRunner::FilterRunner(data::ApplicationState *appState)
        : m_AppState(appState)
    {
    }

    void FilterRunner::ReleaseUnusedStorage()
    {
        m_Pool.ReleaseUnused();
    }

    void FilterRunner::Run(const Request &request)
    {
        TF3D_PROFILE_SCOPE_DOMAIN("generation/filter", PerformanceMonitor::Domain::Generation);
        TF3D_PROFILE_GPU_SCOPE("generation/filter/gpu");

        ProgramRun run(request, m_Pool);
        if (!run.Prepare([this](const std::string &path) { return LoadShader(path); })) {
            request.input->CopyTo(request.output);
            return;
        }
        if (!run.Run()) {
            return;
        }
        if (const auto *result = run.GetResult()) {
            Merge(request, *result);
        } else {
            request.input->CopyTo(request.output);
        }
    }

    FilterShader *FilterRunner::LoadShader(const std::string &path)
    {
        const auto cached = m_Shaders.find(path);
        if (cached != m_Shaders.end()) {
            return &cached->second;
        }
        bool loaded = false;
        auto shader = m_AppState->resourceManager->LoadComputeShader(path, false, &loaded);
        if (!loaded || !shader) {
            return nullptr;
        }
        std::array<GLint, 3> groupSize = {1, 1, 1};
        glGetProgramiv(shader->GetNativeShader(), GL_COMPUTE_WORK_GROUP_SIZE, groupSize.data());
        return &m_Shaders.emplace(path, FilterShader{std::move(*shader), {std::max(groupSize[0], 1), std::max(groupSize[1], 1)}}).first->second;
    }

    void FilterRunner::Merge(const Request &request, const base::Texture2DStorage &result)
    {
        auto *merge = LoadShader(MergeShader);
        if (merge == nullptr) {
            TF3D_LOG_ERROR("Filter '{}' could not load the merge shader.", request.filter.GetName());
            request.input->CopyTo(request.output);
            return;
        }

        auto &shader = merge->program;
        shader.Bind();
        shader.SetUniform1i("u_Resolution", request.context.tileResolution);
        shader.SetUniform1f("u_Strength", request.state.strength);
        shader.SetUniform1i("u_MergeMode", static_cast<int>(request.state.mergeMode));
        auto *mask = request.state.useMask ? request.filter.GetMaskTexture() : nullptr;
        shader.SetUniform1i("u_UseMask", mask != nullptr ? 1 : 0);
        shader.SetUniform1i("u_InvertMask", request.state.invertMask ? 1 : 0);

        request.input->BindAsTexture(0);
        result.Bind(1);
        if (mask != nullptr) {
            mask->Bind(2);
        }
        request.output->Bind(0);
        shader.Dispatch(GroupCount(request.context.tileResolution, merge->groupSize[0]),
                        GroupCount(request.context.tileResolution, merge->groupSize[1]), 1);
        shader.SetMemoryBarrier();
    }

} // namespace tf3d::generators
