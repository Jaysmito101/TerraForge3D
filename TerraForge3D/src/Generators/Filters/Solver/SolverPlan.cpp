#include "Generators/Filters/Solver/SolverPlan.h"

#include "Data/ApplicationState.h"
#include "Data/ResourceManager.h"

#include <algorithm>
#include <bit>
#include <filesystem>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace tf3d::generators
{

    namespace
    {
        constexpr std::pair<std::string_view, GLenum> Formats[] = {
            {"R16F", GL_R16F},
            {"R32F", GL_R32F},
            {"RG16F", GL_RG16F},
            {"RG32F", GL_RG32F},
            {"RGBA16F", GL_RGBA16F},
            {"RGBA32F", GL_RGBA32F},
            {"R8UI", GL_R8UI},
            {"R32UI", GL_R32UI},
        };
        constexpr const char *BedName = "Bed";
        constexpr GLenum BedFormat    = GL_RG32F;

        [[noreturn]] void Fail(const std::string &reason)
        {
            throw std::runtime_error(reason);
        }

        const nlohmann::json &Member(const nlohmann::json &object, const char *key, const nlohmann::json &fallback)
        {
            const auto member = object.find(key);
            return member == object.end() ? fallback : *member;
        }

        class PlanBuilder
        {
        public:
            PlanBuilder(data::ApplicationState *appState, SolverShaderCache &shaders, const BiomeFilter &filter,
                        const BiomeFilter::State &state, int32_t resolution)
                : m_AppState(appState), m_Shaders(shaders), m_Filter(filter), m_State(state), m_Resolution(resolution)
            {
            }

            SolverPlan Build(const nlohmann::json &execution)
            {
                Scope scope;
                scope.uniforms = Member(execution, "Uniforms", Object);
                m_Plan.fields.push_back({BedFormat, true, {}});
                scope.fields[BedName] = {SolverPlan::BedField, false};
                AddFields(execution, scope);
                for (const auto &declaration : Member(execution, "Operators", Array)) {
                    AddOperator(declaration, scope);
                }

                m_Plan.setup  = BuildPasses(execution, "Setup", scope);
                m_Plan.steps  = BuildPasses(execution, "Steps", scope);
                m_Plan.finish = BuildPasses(execution, "Finish", scope);
                if (m_Plan.steps.empty()) {
                    Fail("has no solver Steps");
                }
                MarkSharedShaders();
                return std::move(m_Plan);
            }

        private:
            struct Binding {
                size_t field  = 0;
                bool readOnly = false;
            };

            struct Scope {
                std::unordered_map<std::string, Binding> fields;
                nlohmann::json uniforms;
                nlohmann::json settings = nlohmann::json::object();
            };

            static Binding Find(const Scope &scope, const std::string &name)
            {
                const auto field = scope.fields.find(name);
                if (field == scope.fields.end()) {
                    Fail("references unknown solver field '" + name + "'");
                }
                return field->second;
            }

            static void Declare(Scope &scope, const std::string &name, Binding binding)
            {
                if (name.empty() || !scope.fields.emplace(name, binding).second) {
                    Fail("has an unnamed or duplicate solver field '" + name + "'");
                }
            }

            void AddFields(const nlohmann::json &owner, Scope &scope)
            {
                for (const auto &declaration : Member(owner, "Fields", Array)) {
                    const std::string name       = declaration.value("Name", "");
                    const std::string formatName = declaration.value("Format", "");
                    const auto *format           = std::find_if(std::begin(Formats), std::end(Formats), [&](const auto &entry) {
                        return entry.first == formatName;
                    });
                    if (format == std::end(Formats)) {
                        Fail("has solver field '" + name + "' with unsupported format '" + formatName + "'");
                    }
                    Declare(scope, name, {m_Plan.fields.size(), false});
                    m_Plan.fields.push_back({format->second, declaration.value("DoubleBuffered", false), {}});
                }
            }

            void AddOperator(const nlohmann::json &declaration, Scope &parent)
            {
                Scope scope;
                scope.settings = Member(declaration, "Settings", Object);
                scope.uniforms = parent.uniforms;
                scope.uniforms.update(Member(declaration, "Uniforms", Object));
                for (const auto &[name, source] : Member(declaration, "Inputs", Object).items()) {
                    Declare(scope, name, {Find(parent, source.get<std::string>()).field, true});
                }
                AddFields(declaration, scope);

                SolverOperator solverOperator;
                solverOperator.interval = std::max(ReadInteger(Member(declaration, "Interval", 0), scope), 0);
                solverOperator.passes   = BuildPasses(declaration, "Passes", scope);
                if (solverOperator.passes.empty()) {
                    Fail("has a solver operator without Passes");
                }
                for (const auto &[name, source] : Member(declaration, "Outputs", Object).items()) {
                    Declare(parent, name, {Find(scope, source.get<std::string>()).field, true});
                }
                m_Plan.operators.push_back(std::move(solverOperator));
            }

            int32_t ReadInteger(const nlohmann::json &value, const Scope &scope) const
            {
                if (value.is_number()) {
                    return value.get<int32_t>();
                }
                if (value.is_object() && value.contains("Setting")) {
                    const std::string name = value["Setting"].get<std::string>();
                    if (!scope.settings.contains(name)) {
                        Fail("references unknown operator setting '" + name + "'");
                    }
                    const auto &setting = scope.settings[name];
                    if (setting.is_object() && setting.contains("Setting")) {
                        Fail("has operator setting '" + name + "' that refers to another setting");
                    }
                    return ReadInteger(setting, scope);
                }
                if (value.is_object() && value.contains("Parameter")) {
                    const std::string name = value["Parameter"].get<std::string>();
                    if (m_Filter.FindParameterMetadata(name) == nullptr) {
                        Fail("references unknown inspector parameter '" + name + "'");
                    }
                    return m_State.values.Root().Get(name, 0);
                }
                Fail("expects a number, a Setting or a Parameter instead of " + value.dump());
            }

            std::vector<SolverPass> BuildPasses(const nlohmann::json &owner, const char *group, const Scope &scope)
            {
                std::vector<SolverPass> passes;
                for (const auto &declaration : Member(owner, group, Array)) {
                    passes.push_back(BuildPass(declaration, scope));
                }
                return passes;
            }

            SolverPass BuildPass(const nlohmann::json &declaration, const Scope &scope)
            {
                SolverPass pass;
                const std::string phase = declaration.value("Phase", "");
                const std::string path  = declaration.value("Shader", "");
                const std::string label = path.empty() ? phase : path;
                pass.shader             = path.empty() ? m_Filter.GetPhaseShader(m_AppState, phase) : m_Shaders.Load(m_AppState, path);
                if (pass.shader == nullptr) {
                    Fail("is missing solver shader '" + label + "'");
                }
                pass.uniforms = scope.uniforms;
                pass.uniforms.update(Member(declaration, "Uniforms", Object));

                std::array<GLint, 3> groupSize = {1, 1, 1};
                glGetProgramiv(pass.shader->GetNativeShader(), GL_COMPUTE_WORK_GROUP_SIZE, groupSize.data());
                pass.groupSize             = {std::max(groupSize[0], 1), std::max(groupSize[1], 1)};
                const std::string dispatch = declaration.value("Dispatch", "Grid");
                if (dispatch != "Grid" && dispatch != "Lines") {
                    Fail("uses unknown Dispatch '" + dispatch + "' in '" + label + "'");
                }
                pass.dispatch = dispatch == "Lines" ? SolverPass::Dispatch::Lines : SolverPass::Dispatch::Grid;
                pass.every    = std::max(ReadInteger(Member(declaration, "Every", 1), scope), 1);
                pass.cost     = std::max(ReadInteger(Member(declaration, "Cost", 1), scope), 1);
                ReadRepeat(Member(declaration, "Repeat", 1), scope, pass);

                for (const auto &name : Member(declaration, "Reads", Array)) {
                    pass.reads.push_back(Find(scope, name.get<std::string>()).field);
                }
                for (const auto &[key, fields] : {std::pair{"Writes", &pass.writes}, std::pair{"Updates", &pass.updates}}) {
                    for (const auto &entry : Member(declaration, key, Array)) {
                        const std::string name = entry.get<std::string>();
                        const Binding binding  = Find(scope, name);
                        if (binding.readOnly) {
                            Fail("writes read-only solver field '" + name + "' in '" + label + "'");
                        }
                        fields->push_back(binding.field);
                    }
                }
                for (const size_t field : pass.writes) {
                    if (!m_Plan.fields[field].doubleBuffered && std::ranges::find(pass.reads, field) != pass.reads.end()) {
                        Fail("reads and writes a single-buffered solver field in '" + label + "'");
                    }
                }
                return pass;
            }

            void ReadRepeat(const nlohmann::json &repeat, const Scope &scope, SolverPass &pass) const
            {
                if (repeat.is_object() && repeat.contains("HalveFrom")) {
                    const int32_t divisor = std::max(ReadInteger(repeat["HalveFrom"], scope), 1);
                    pass.firstStride      = std::max(m_Resolution / divisor, 1);
                    pass.repeats          = static_cast<int32_t>(std::bit_width(static_cast<uint32_t>(pass.firstStride)));
                    pass.firstRepeats     = pass.repeats;
                    return;
                }
                const bool detailed = repeat.is_object() && repeat.contains("Count");
                pass.repeats        = std::max(ReadInteger(detailed ? repeat["Count"] : repeat, scope), 0);
                pass.firstRepeats   = detailed && repeat.contains("First") ? std::max(ReadInteger(repeat["First"], scope), 0) : pass.repeats;
            }

            void MarkSharedShaders()
            {
                std::vector<SolverPass *> passes;
                const auto collect = [&](std::vector<SolverPass> &group) {
                    for (auto &pass : group) {
                        passes.push_back(&pass);
                    }
                };
                for (auto &solverOperator : m_Plan.operators) {
                    collect(solverOperator.passes);
                }
                collect(m_Plan.setup);
                collect(m_Plan.steps);
                collect(m_Plan.finish);
                for (auto *pass : passes) {
                    pass->rebindUniforms = std::ranges::any_of(passes, [&](const SolverPass *other) {
                        return other->shader == pass->shader && other->uniforms != pass->uniforms;
                    });
                }
            }

            inline static const nlohmann::json Object = nlohmann::json::object();
            inline static const nlohmann::json Array  = nlohmann::json::array();

            data::ApplicationState *m_AppState;
            SolverShaderCache &m_Shaders;
            const BiomeFilter &m_Filter;
            const BiomeFilter::State &m_State;
            int32_t m_Resolution;
            SolverPlan m_Plan;
        };
    } // namespace

    base::ComputeShader *SolverShaderCache::Load(data::ApplicationState *appState, const std::string &path)
    {
        const std::string key = std::filesystem::path(path).replace_extension().generic_string();
        const auto cached     = m_Shaders.find(key);
        if (cached != m_Shaders.end()) {
            return &cached->second;
        }
        bool loaded = false;
        auto shader = appState->resourceManager->LoadComputeShader(key, false, &loaded);
        if (!loaded || !shader) {
            return nullptr;
        }
        return &m_Shaders.emplace(key, std::move(*shader)).first->second;
    }

    std::optional<SolverPlan> BuildSolverPlan(data::ApplicationState *appState,
                                              SolverShaderCache &shaders,
                                              const BiomeFilter &filter,
                                              const BiomeFilter::State &state,
                                              int32_t resolution)
    {
        try {
            return PlanBuilder(appState, shaders, filter, state, resolution).Build(filter.GetDefinition()->GetRuntime().execution);
        } catch (const std::exception &error) {
            TF3D_LOG_ERROR("Filter '{}' {}.", filter.GetName(), error.what());
            return std::nullopt;
        }
    }

} // namespace tf3d::generators
