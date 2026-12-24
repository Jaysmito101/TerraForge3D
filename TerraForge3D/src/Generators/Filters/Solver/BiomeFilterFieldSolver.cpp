#include "Generators/Filters/Solver/BiomeFilterFieldSolver.h"

#include "Data/ApplicationState.h"
#include "Profiler.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tf3d::generators
{

    namespace
    {
        constexpr int32_t GroupSize     = 16;
        constexpr int32_t MinResolution = 16;
        constexpr int32_t MaxIterations = 4096;
        constexpr int32_t InitialSweeps = 16;
        constexpr int32_t UpdateSweeps  = 4;
        constexpr const char *BedName   = "Bed";
        constexpr GLenum BedFormat      = GL_RG32F;
        constexpr uint32_t InputUnit    = 0;
        constexpr uint32_t BedUnit      = 1;
        constexpr uint32_t OutputUnit   = 2;

        struct Field {
            std::string name;
            GLenum format       = GL_NONE;
            bool doubleBuffered = false;
            bool drainageOutput = false;
            std::array<SolverTexturePool::Lease, 2> textures;
        };

        struct Pass {
            base::ComputeShader *shader = nullptr;
            std::vector<size_t> reads;   // Texture units, in order.
            std::vector<size_t> writes;  // Image units, in order.
            std::vector<size_t> updates; // Image units after the writes, read-write.
            int32_t every = 1;           // Runs on the last of every N steps.
        };

        struct Plan {
            std::vector<Field> fields;
            std::vector<Pass> setup;
            std::vector<Pass> steps;
            std::vector<Pass> finish;
            nlohmann::json uniforms;
            bool hasDrainage         = false;
            int32_t drainageInterval = 1;
            size_t drainageField     = 0;
            DrainageSolver::Settings drainage;
        };

        // Returns GL_NONE for names the solver does not support. Solver formats do not
        // follow the user's height-field storage setting: small per-step height changes
        // would vanish in half precision.
        GLenum FormatFromName(std::string_view name)
        {
            if (name == "R16F") {
                return GL_R16F;
            }
            if (name == "R32F") {
                return GL_R32F;
            }
            if (name == "RG32F") {
                return GL_RG32F;
            }
            if (name == "RGBA16F") {
                return GL_RGBA16F;
            }
            return GL_NONE;
        }

        class PlanBuilder
        {
        public:
            PlanBuilder(data::ApplicationState *appState, const BiomeFilter &filter)
                : m_AppState(appState), m_Filter(filter)
            {
            }

            bool Build(const nlohmann::json &execution, Plan &plan) const
            {
                plan.uniforms = execution.value("Uniforms", nlohmann::json::object());
                plan.fields.push_back({BedName, BedFormat, true, false, {}});
                for (const auto &declaration : execution.value("Fields", nlohmann::json::array())) {
                    Field field;
                    field.name           = declaration.value("Name", "");
                    field.format         = FormatFromName(declaration.value("Format", ""));
                    field.doubleBuffered = declaration.value("DoubleBuffered", false);
                    if (field.name.empty() || field.format == GL_NONE || Find(plan, field.name) < plan.fields.size()) {
                        return Fail("has an invalid or duplicate solver field '" + field.name + "'");
                    }
                    plan.fields.push_back(std::move(field));
                }

                if (execution.contains("Drainage")) {
                    const auto &drainage   = execution["Drainage"];
                    const std::string mode = drainage.value("Mode", "Channels");
                    const std::string name = drainage.value("Output", "");
                    if ((mode != "Channels" && mode != "Spill") || name.empty() || Find(plan, name) < plan.fields.size()) {
                        return Fail("has an invalid Drainage description");
                    }
                    plan.hasDrainage            = true;
                    plan.drainageInterval       = std::max(drainage.value("Interval", 48), 1);
                    plan.drainage.mode          = mode == "Spill" ? DrainageSolver::Mode::Spill : DrainageSolver::Mode::Channels;
                    plan.drainage.spreadDivisor = drainage.value("SpreadDivisor", 64);
                    plan.drainageField          = plan.fields.size();
                    plan.fields.push_back({name, GL_NONE, false, true, {}});
                }

                return BuildPasses(execution, "Setup", plan, plan.setup) &&
                       BuildPasses(execution, "Steps", plan, plan.steps) &&
                       BuildPasses(execution, "Finish", plan, plan.finish) &&
                       (!plan.steps.empty() || Fail("has no solver Steps"));
            }

        private:
            static size_t Find(const Plan &plan, const std::string &name)
            {
                const auto field = std::find_if(plan.fields.begin(), plan.fields.end(), [&](const Field &candidate) {
                    return candidate.name == name;
                });
                return static_cast<size_t>(std::distance(plan.fields.begin(), field));
            }

            bool Fail(const std::string &reason) const
            {
                TF3D_LOG_ERROR("Filter '{}' {}.", m_Filter.GetName(), reason);
                return false;
            }

            bool BuildPasses(const nlohmann::json &execution, const char *group, const Plan &plan, std::vector<Pass> &passes) const
            {
                for (const auto &declaration : execution.value(group, nlohmann::json::array())) {
                    const std::string phase = declaration.value("Phase", "");
                    Pass pass;
                    pass.shader = m_Filter.GetPhaseShader(m_AppState, phase);
                    pass.every  = std::max(declaration.value("Every", 1), 1);
                    if (pass.shader == nullptr) {
                        return Fail("is missing solver phase '" + phase + "'");
                    }

                    const std::pair<const char *, std::vector<size_t> *> bindings[] = {
                        {"Reads", &pass.reads}, {"Writes", &pass.writes}, {"Updates", &pass.updates}};
                    for (const auto &[key, indices] : bindings) {
                        for (const auto &name : declaration.value(key, std::vector<std::string>{})) {
                            const size_t index = Find(plan, name);
                            if (index == plan.fields.size()) {
                                return Fail("phase '" + phase + "' references unknown field '" + name + "'");
                            }
                            const Field &field = plan.fields[index];
                            if (field.drainageOutput && indices != &pass.reads) {
                                return Fail("phase '" + phase + "' writes the drainage output '" + name + "'");
                            }
                            if (!field.doubleBuffered && indices == &pass.writes &&
                                std::find(pass.reads.begin(), pass.reads.end(), index) != pass.reads.end()) {
                                return Fail("phase '" + phase + "' reads and writes single-buffered field '" + name + "'");
                            }
                            indices->push_back(index);
                        }
                    }
                    passes.push_back(std::move(pass));
                }
                return true;
            }

            data::ApplicationState *m_AppState;
            const BiomeFilter &m_Filter;
        };

        void BindPassFields(const Pass &pass, const Plan &plan)
        {
            uint32_t textureUnit = 0;
            for (const size_t index : pass.reads) {
                plan.fields[index].textures[0]->Bind(textureUnit++);
            }
            uint32_t imageUnit = 0;
            for (const size_t index : pass.writes) {
                const Field &field = plan.fields[index];
                field.textures[field.doubleBuffered ? 1 : 0]->BindImage(imageUnit++, GL_WRITE_ONLY);
            }
            for (const size_t index : pass.updates) {
                plan.fields[index].textures[0]->BindImage(imageUnit++, GL_READ_WRITE);
            }
        }
    } // namespace

    BiomeFilterFieldSolver::BiomeFilterFieldSolver(data::ApplicationState *appState)
        : m_AppState(appState), m_Drainage(appState)
    {
    }

    void BiomeFilterFieldSolver::ReleaseUnusedStorage()
    {
        m_Pool.ReleaseUnused();
    }

    BiomeFilterFieldSolver::Result BiomeFilterFieldSolver::Run(const Request &request)
    {
        TF3D_PROFILE_SCOPE_DOMAIN("generation/field-solver", PerformanceMonitor::Domain::Generation);
        TF3D_PROFILE_GPU_SCOPE("generation/field-solver/gpu");

        const auto &execution = request.filter.GetDefinition()->GetRuntime().execution;
        Plan plan;
        if (!PlanBuilder(m_AppState, request.filter).Build(execution, plan)) {
            return Result::Failed;
        }
        auto *initialize = request.filter.GetPhaseShader(m_AppState, "Initialize");
        auto *resolve    = request.filter.GetPhaseShader(m_AppState, "Resolve");
        if (initialize == nullptr || resolve == nullptr) {
            TF3D_LOG_ERROR("Filter '{}' is missing its Initialize or Resolve phase.", request.filter.GetName());
            return Result::Failed;
        }

        // A detail setting of zero, or one above the terrain resolution, solves on the terrain grid.
        const auto readInteger = [&](const char *key, int32_t fallback) {
            const std::string parameter = execution.value(key, "");
            return parameter.empty() ? fallback : request.state.values.Root().Get(parameter, fallback);
        };
        const int32_t terrainResolution = request.context.tileResolution;
        const int32_t detail            = readInteger("ResolutionParameter", 0);
        const int32_t resolution        = detail > 0 ? std::min(std::max(detail, MinResolution), terrainResolution) : terrainResolution;
        const int32_t groups            = (resolution + GroupSize - 1) / GroupSize;
        const int64_t texels            = static_cast<int64_t>(resolution) * resolution;

        // Explicit flow needs a time step proportional to the cell size. Such
        // models declare their steps per iteration at a 512 grid.
        int32_t stepsPerIteration = 1;
        if (execution.contains("StepsPerIterationAt512")) {
            const float steps = execution["StepsPerIterationAt512"].get<float>() * static_cast<float>(resolution) / 512.0f;
            stepsPerIteration = std::max(static_cast<int32_t>(std::lround(steps)), 1);
        }
        const int32_t iterations = std::clamp(readInteger("IterationsParameter", 1), 0, MaxIterations);
        const int32_t stepCount  = iterations * stepsPerIteration;

        for (auto &field : plan.fields) {
            if (field.drainageOutput) {
                continue;
            }
            for (int32_t buffer = 0; buffer < (field.doubleBuffered ? 2 : 1); ++buffer) {
                field.textures[buffer] = m_Pool.Acquire(field.format, resolution);
            }
            field.textures[0]->Clear();
        }
        auto &bed = plan.fields.front();

        SolverDispatchQueue queue(request.context);
        const auto setUniforms = [&](base::ComputeShader &shader) {
            shader.Bind();
            shader.SetUniform1i("u_Resolution", resolution);
            shader.SetUniform1i("u_TerrainResolution", terrainResolution);
            request.bindUniforms(&shader, plan.uniforms);
        };
        const auto runPass = [&](const Pass &pass, int32_t step) {
            pass.shader->Bind();
            pass.shader->SetUniform1i("u_Step", step);
            BindPassFields(pass, plan);
            const bool current = queue.Dispatch(*pass.shader, groups, groups, texels);
            for (const size_t index : pass.writes) {
                if (plan.fields[index].doubleBuffered) {
                    std::swap(plan.fields[index].textures[0], plan.fields[index].textures[1]);
                }
            }
            return current;
        };
        const auto runPasses = [&](const std::vector<Pass> &passes) {
            return std::all_of(passes.begin(), passes.end(), [&](const Pass &pass) { return runPass(pass, stepCount); });
        };

        // Uniforms persist in each program, so only u_Step changes between steps.
        for (const auto *passes : {&plan.setup, &plan.steps, &plan.finish}) {
            for (const auto &pass : *passes) {
                setUniforms(*pass.shader);
            }
        }

        setUniforms(*initialize);
        request.statistics->Bind(request.statisticsBinding);
        request.input->BindAsTexture(InputUnit);
        bed.textures[0]->BindImage(0, GL_WRITE_ONLY);
        if (!queue.Dispatch(*initialize, groups, groups, texels) || !runPasses(plan.setup)) {
            return Result::Cancelled;
        }

        const auto bindDrainageUniforms = [&](base::ComputeShader &shader) {
            request.bindUniforms(&shader, plan.uniforms);
        };
        for (int32_t step = 0; step < stepCount; ++step) {
            if (plan.hasDrainage && step % plan.drainageInterval == 0) {
                auto &output = plan.fields[plan.drainageField].textures[0];
                output.reset();
                plan.drainage.sweeps = step == 0 ? InitialSweeps : UpdateSweeps;
                output               = m_Drainage.Update(queue, m_Pool, *bed.textures[0], plan.drainage, bindDrainageUniforms);
                if (output == nullptr) {
                    return m_Drainage.Failed() ? Result::Failed : Result::Cancelled;
                }
            }
            for (const auto &pass : plan.steps) {
                if (step % pass.every == pass.every - 1 && !runPass(pass, step)) {
                    return Result::Cancelled;
                }
            }
        }
        if (!runPasses(plan.finish)) {
            return Result::Cancelled;
        }

        setUniforms(*resolve);
        request.statistics->Bind(request.statisticsBinding);
        request.input->BindAsTexture(InputUnit);
        bed.textures[0]->Bind(BedUnit);
        request.output->Bind(OutputUnit);
        const int32_t terrainGroups = (terrainResolution + GroupSize - 1) / GroupSize;
        const int64_t terrainTexels = static_cast<int64_t>(terrainResolution) * terrainResolution;
        return queue.Dispatch(*resolve, terrainGroups, terrainGroups, terrainTexels) ? Result::Completed : Result::Cancelled;
    }

} // namespace tf3d::generators
