#include "Generators/Filters/Solver/BiomeFilterFieldSolver.h"

#include "Data/ApplicationState.h"
#include "Generators/Filters/Solver/SolverDispatchQueue.h"
#include "Profiler.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace tf3d::generators
{

    namespace
    {
        constexpr int32_t GroupSize     = 16;
        constexpr int32_t MinResolution = 16;
        constexpr int32_t MaxIterations = 4096;
        constexpr uint32_t InputUnit    = 0;
        constexpr uint32_t BedUnit      = 1;
        constexpr uint32_t OutputUnit   = 2;

        void BindPassFields(const SolverPass &pass, const SolverPlan &plan)
        {
            uint32_t textureUnit = 0;
            for (const size_t index : pass.reads) {
                plan.fields[index].textures[0]->Bind(textureUnit++);
            }
            uint32_t imageUnit = 0;
            for (const size_t index : pass.writes) {
                const SolverField &field = plan.fields[index];
                field.textures[field.doubleBuffered ? 1 : 0]->BindImage(imageUnit++, GL_WRITE_ONLY);
            }
            for (const size_t index : pass.updates) {
                plan.fields[index].textures[0]->BindImage(imageUnit++, GL_READ_WRITE);
            }
        }
    } // namespace

    BiomeFilterFieldSolver::BiomeFilterFieldSolver(data::ApplicationState *appState)
        : m_AppState(appState)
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
        auto *initialize      = request.filter.GetPhaseShader(m_AppState, "Initialize");
        auto *resolve         = request.filter.GetPhaseShader(m_AppState, "Resolve");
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

        auto plan = BuildSolverPlan(m_AppState, m_Shaders, request.filter, request.state, resolution);
        if (!plan) {
            return Result::Failed;
        }

        // Explicit flow needs a time step proportional to the cell size. Such
        // models declare their steps per iteration at a 512 grid.
        int32_t stepsPerIteration = 1;
        if (execution.contains("StepsPerIterationAt512")) {
            const float steps = execution["StepsPerIterationAt512"].get<float>() * static_cast<float>(resolution) / 512.0f;
            stepsPerIteration = std::max(static_cast<int32_t>(std::lround(steps)), 1);
        }
        const int32_t iterations = std::clamp(readInteger("IterationsParameter", 1), 0, MaxIterations);
        const int32_t stepCount  = iterations * stepsPerIteration;

        for (auto &field : plan->fields) {
            for (int32_t buffer = 0; buffer < (field.doubleBuffered ? 2 : 1); ++buffer) {
                field.textures[buffer] = m_Pool.Acquire(field.format, resolution);
            }
            field.textures[0]->Clear();
        }
        auto &bed = plan->fields[SolverPlan::BedField];

        SolverDispatchQueue queue(request.context);
        const auto uniforms    = execution.value("Uniforms", nlohmann::json::object());
        const auto setUniforms = [&](base::ComputeShader &shader, const nlohmann::json &bindings) {
            shader.Bind();
            shader.SetUniform1i("u_Resolution", resolution);
            shader.SetUniform1i("u_TerrainResolution", terrainResolution);
            request.bindUniforms(&shader, bindings);
        };
        const auto runPass = [&](SolverPass &pass, int32_t step) {
            if (pass.rebindUniforms) {
                setUniforms(*pass.shader, pass.uniforms);
            }
            pass.shader->Bind();
            pass.shader->SetUniform1i("u_Step", step);
            const int32_t groupsX = (resolution + pass.groupSize[0] - 1) / pass.groupSize[0];
            const int32_t groupsY = pass.dispatch == SolverPass::Dispatch::Lines
                                        ? 1
                                        : (resolution + pass.groupSize[1] - 1) / pass.groupSize[1];
            const int32_t repeats = std::exchange(pass.hasRun, true) ? pass.repeats : pass.firstRepeats;
            for (int32_t repeat = 0; repeat < repeats; ++repeat) {
                pass.shader->SetUniform1i("u_Repeat", repeat);
                pass.shader->SetUniform1i("u_Stride", std::max(pass.firstStride >> std::min(repeat, 31), 1));
                BindPassFields(pass, *plan);
                const bool current = queue.Dispatch(*pass.shader, groupsX, groupsY, texels * pass.cost);
                for (const size_t index : pass.writes) {
                    auto &field = plan->fields[index];
                    if (field.doubleBuffered) {
                        std::swap(field.textures[0], field.textures[1]);
                    }
                }
                if (!current) {
                    return false;
                }
            }
            return true;
        };
        const auto runPasses = [&](std::vector<SolverPass> &passes, int32_t step) {
            return std::all_of(passes.begin(), passes.end(), [&](SolverPass &pass) { return runPass(pass, step); });
        };

        const auto prepare = [&](const std::vector<SolverPass> &passes) {
            for (const auto &pass : passes) {
                setUniforms(*pass.shader, pass.uniforms);
            }
        };
        for (const auto &solverOperator : plan->operators) {
            prepare(solverOperator.passes);
        }
        prepare(plan->setup);
        prepare(plan->steps);
        prepare(plan->finish);

        setUniforms(*initialize, uniforms);
        request.statistics->Bind(request.statisticsBinding);
        request.input->BindAsTexture(InputUnit);
        bed.textures[0]->BindImage(0, GL_WRITE_ONLY);
        if (!queue.Dispatch(*initialize, groups, groups, texels) || !runPasses(plan->setup, stepCount)) {
            return Result::Cancelled;
        }

        for (int32_t step = 0; step < stepCount; ++step) {
            for (auto &solverOperator : plan->operators) {
                const bool due = step == 0 || (solverOperator.interval > 0 && step % solverOperator.interval == 0);
                if (due && !runPasses(solverOperator.passes, step)) {
                    return Result::Cancelled;
                }
            }
            for (auto &pass : plan->steps) {
                if (step % pass.every == pass.every - 1 && !runPass(pass, step)) {
                    return Result::Cancelled;
                }
            }
        }
        if (!runPasses(plan->finish, stepCount)) {
            return Result::Cancelled;
        }

        setUniforms(*resolve, uniforms);
        request.statistics->Bind(request.statisticsBinding);
        request.input->BindAsTexture(InputUnit);
        bed.textures[0]->Bind(BedUnit);
        request.output->Bind(OutputUnit);
        const int32_t terrainGroups = (terrainResolution + GroupSize - 1) / GroupSize;
        const int64_t terrainTexels = static_cast<int64_t>(terrainResolution) * terrainResolution;
        return queue.Dispatch(*resolve, terrainGroups, terrainGroups, terrainTexels) ? Result::Completed : Result::Cancelled;
    }

} // namespace tf3d::generators
