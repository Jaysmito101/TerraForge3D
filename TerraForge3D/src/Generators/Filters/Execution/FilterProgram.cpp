#include "Generators/Filters/Execution/FilterProgram.h"

#include <algorithm>
#include <filesystem>
#include <initializer_list>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <unordered_map>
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

        [[noreturn]] void Fail(const std::string &reason)
        {
            throw std::runtime_error(reason);
        }

        const nlohmann::json &Member(const nlohmann::json &object, const char *key, const nlohmann::json &fallback)
        {
            const auto member = object.find(key);
            if (member == object.end()) {
                return fallback;
            }
            if ((fallback.is_array() && !member->is_array()) || (fallback.is_object() && !member->is_object())) {
                Fail("expects " + std::string(fallback.is_array() ? "a list" : "an object") + " for '" + key + "'");
            }
            return *member;
        }

        void RequireKeys(const nlohmann::json &object, std::string_view what, std::initializer_list<std::string_view> allowed)
        {
            if (!object.is_object()) {
                Fail("expects an object for " + std::string(what));
            }
            for (const auto &[key, value] : object.items()) {
                if (std::ranges::find(allowed, key) == allowed.end()) {
                    Fail("has unknown entry '" + key + "' in " + std::string(what));
                }
            }
        }

        template <typename T>
        bool Contains(const std::vector<T> &values, const T &value)
        {
            return std::ranges::find(values, value) != values.end();
        }

        class ProgramBuilder
        {
        public:
            explicit ProgramBuilder(const inspector::CustomInspector &inspector)
                : m_Inspector(inspector)
            {
            }

            FilterProgram Build(const nlohmann::json &runtime)
            {
                RequireKeys(runtime, "Runtime", {"Defaults", "Statistics", "Resolution", "Uniforms", "Fields", "Steps"});

                Scope scope;
                scope.fields["Input"]  = {FilterFieldId::Input, true};
                scope.fields["Output"] = {FilterFieldId::Output, false};
                scope.uniforms.Add(Member(runtime, "Uniforms", Object), m_Inspector);
                AddFields(runtime, scope);
                m_HasResolution      = runtime.contains("Resolution");
                m_Program.resolution = ReadNumber(Member(runtime, "Resolution", 0), scope);
                m_Program.steps      = BuildSteps(runtime, scope, {});

                std::vector<FilterPass *> passes;
                CollectPasses(m_Program.steps, passes);
                if (std::ranges::none_of(passes, [](const FilterPass *pass) { return Contains(pass->writes, FilterFieldId::Output); })) {
                    Fail("has no step that writes Output");
                }
                for (auto *pass : passes) {
                    pass->rebindUniforms = pass->uniforms.UsesTexture() || std::ranges::any_of(passes, [&](const FilterPass *other) {
                                               return other->shader == pass->shader && other->uniforms != pass->uniforms;
                                           });
                }
                return std::move(m_Program);
            }

        private:
            struct Binding {
                FilterFieldId field = FilterFieldId::Input;
                bool readOnly       = false;
            };

            struct Scope {
                std::unordered_map<std::string, Binding> fields;
                inspector::CustomInspectorUniforms uniforms;
                nlohmann::json settings = nlohmann::json::object();
            };

            struct Position {
                bool inLoop = false;
                std::optional<FilterSchedule> schedule;
            };

            static Binding Find(const Scope &scope, const std::string &name)
            {
                const auto field = scope.fields.find(name);
                if (field == scope.fields.end()) {
                    Fail("references unknown field '" + name + "'");
                }
                return field->second;
            }

            static void Declare(Scope &scope, const std::string &name, Binding binding)
            {
                if (name.empty() || !scope.fields.emplace(name, binding).second) {
                    Fail("has an unnamed or duplicate field '" + name + "'");
                }
            }

            void AddFields(const nlohmann::json &owner, Scope &scope)
            {
                for (const auto &[name, value] : Member(owner, "Fields", Object).items()) {
                    const std::string formatName = value.get<std::string>();
                    const auto *format           = std::ranges::find(Formats, formatName, &std::pair<std::string_view, GLenum>::first);
                    if (format == std::end(Formats)) {
                        Fail("has field '" + name + "' with unsupported format '" + formatName + "'");
                    }
                    const size_t id = static_cast<size_t>(FilterFieldId::FirstDeclared) + m_Program.fieldFormats.size();
                    Declare(scope, name, {static_cast<FilterFieldId>(id), false});
                    m_Program.fieldFormats.push_back(format->second);
                }
            }

            FilterNumber ReadNumber(const nlohmann::json &value, const Scope &scope) const
            {
                if (value.is_number_integer()) {
                    return value.get<int32_t>();
                }
                if (value.is_string()) {
                    const std::string name = value.get<std::string>();
                    if (inspector::RequireParameter(m_Inspector, name).GetType() != inspector::CustomInspectorValueType::Int) {
                        Fail("needs the inspector parameter '" + name + "' to be an Int");
                    }
                    return FilterParameter{name};
                }
                if (value.is_object() && value.contains("Setting")) {
                    const std::string name = value["Setting"].get<std::string>();
                    const auto setting     = scope.settings.find(name);
                    if (setting == scope.settings.end() || setting->is_object()) {
                        Fail("references unknown or nested setting '" + name + "'");
                    }
                    return ReadNumber(*setting, scope);
                }
                Fail("expects a whole number, an inspector parameter or a Setting instead of " + value.dump());
            }

            std::vector<FilterStep> BuildSteps(const nlohmann::json &owner, Scope &scope, const Position &position)
            {
                const auto &declarations = Member(owner, "Steps", Array);
                if (declarations.empty()) {
                    Fail("needs a list of Steps");
                }
                std::vector<FilterStep> steps;
                for (const auto &declaration : declarations) {
                    if (declaration.contains("Shader")) {
                        steps.push_back({ReadSchedule(declaration, "Every", FilterSchedule::Turn::Last, scope, position),
                                         BuildPass(declaration, scope)});
                    } else if (declaration.contains("Repeat")) {
                        steps.push_back({ReadSchedule(declaration, "Every", FilterSchedule::Turn::Last, scope, position),
                                         BuildLoop(declaration, scope)});
                    } else {
                        std::ranges::move(BuildGroup(declaration, scope, position), std::back_inserter(steps));
                    }
                }
                return steps;
            }

            FilterSchedule ReadSchedule(const nlohmann::json &declaration, const char *key, FilterSchedule::Turn turn,
                                        const Scope &scope, const Position &position) const
            {
                if (!declaration.contains(key)) {
                    return position.schedule.value_or(FilterSchedule{});
                }
                if (!position.inLoop) {
                    Fail("uses " + std::string(key) + " outside a Repeat");
                }
                if (position.schedule) {
                    Fail("uses " + std::string(key) + " inside a group that already has an Interval");
                }
                return {ReadNumber(declaration[key], scope), turn};
            }

            FilterLoop BuildLoop(const nlohmann::json &declaration, Scope &scope)
            {
                RequireKeys(declaration, "a Repeat step", {"Repeat", "StepsPerIterationAt512", "Steps", "Every"});
                FilterLoop loop;
                loop.index         = m_Program.loopCount++;
                const auto &repeat = declaration["Repeat"];
                const bool halving = repeat.is_object() && repeat.contains("HalveFrom");
                if (halving) {
                    RequireKeys(repeat, "Repeat", {"HalveFrom"});
                    loop.repeat = FilterRepeatHalving{ReadNumber(repeat["HalveFrom"], scope)};
                } else {
                    FilterRepeatCount count;
                    if (repeat.is_object() && repeat.contains("Count")) {
                        RequireKeys(repeat, "Repeat", {"First", "Count"});
                        count.later = ReadNumber(repeat["Count"], scope);
                        count.first = repeat.contains("First") ? ReadNumber(repeat["First"], scope) : count.later;
                    } else {
                        count.first = count.later = ReadNumber(repeat, scope);
                    }
                    count.stepsPerCountAt512 = declaration.value("StepsPerIterationAt512", 0.0f);
                    loop.repeat              = std::move(count);
                }
                if (halving && declaration.contains("StepsPerIterationAt512")) {
                    Fail("combines StepsPerIterationAt512 with HalveFrom");
                }
                loop.steps = BuildSteps(declaration, scope, {true, std::nullopt});
                return loop;
            }

            std::vector<FilterStep> BuildGroup(const nlohmann::json &declaration, Scope &parent, Position position)
            {
                RequireKeys(declaration, "a step without Shader or Repeat",
                            {"Interval", "Inputs", "Outputs", "Settings", "Uniforms", "Fields", "Steps"});
                Scope scope;
                scope.settings = Member(declaration, "Settings", Object);
                scope.uniforms = parent.uniforms;
                scope.uniforms.Add(Member(declaration, "Uniforms", Object), m_Inspector);
                for (const auto &[name, source] : Member(declaration, "Inputs", Object).items()) {
                    Declare(scope, name, {Find(parent, source.get<std::string>()).field, true});
                }
                AddFields(declaration, scope);

                if (declaration.contains("Interval")) {
                    position.schedule = ReadSchedule(declaration, "Interval", FilterSchedule::Turn::First, scope, position);
                }
                auto steps = BuildSteps(declaration, scope, position);
                for (const auto &[name, source] : Member(declaration, "Outputs", Object).items()) {
                    Declare(parent, name, {Find(scope, source.get<std::string>()).field, true});
                }
                return steps;
            }

            FilterPass BuildPass(const nlohmann::json &declaration, const Scope &scope) const
            {
                RequireKeys(declaration, "a Shader step",
                            {"Shader", "Reads", "Writes", "Updates", "Uniforms", "Dispatch", "Cost", "Every"});
                const std::filesystem::path path = declaration["Shader"].get<std::string>();
                if (path.empty() || path.is_absolute()) {
                    Fail("has an empty or absolute shader path");
                }

                FilterPass pass;
                pass.shader   = std::filesystem::path(path).replace_extension().generic_string();
                pass.uniforms = scope.uniforms;
                pass.uniforms.Add(Member(declaration, "Uniforms", Object), m_Inspector);
                pass.cost = ReadNumber(Member(declaration, "Cost", 1), scope);

                const std::string dispatch = declaration.value("Dispatch", "Grid");
                if (dispatch != "Grid" && dispatch != "Lines") {
                    Fail("uses unknown Dispatch '" + dispatch + "' in '" + pass.shader + "'");
                }
                pass.dispatch = dispatch == "Lines" ? FilterPass::Dispatch::Lines : FilterPass::Dispatch::Grid;

                if (!declaration.contains("Reads") && !declaration.contains("Writes") && !declaration.contains("Updates")) {
                    if (m_HasResolution) {
                        Fail("needs Reads and Writes in '" + pass.shader + "' because it sets a Resolution");
                    }
                    pass.reads  = {Find(scope, "Output").field};
                    pass.writes = {Find(scope, "Output").field};
                    return pass;
                }

                for (const auto &name : Member(declaration, "Reads", Array)) {
                    pass.reads.push_back(Find(scope, name.get<std::string>()).field);
                }
                ReadTargets(declaration, "Writes", scope, pass, pass.writes);
                ReadTargets(declaration, "Updates", scope, pass, pass.updates);
                CheckFields(pass);
                return pass;
            }

            static void ReadTargets(const nlohmann::json &declaration, const char *key, const Scope &scope,
                                    const FilterPass &pass, std::vector<FilterFieldId> &targets)
            {
                for (const auto &entry : Member(declaration, key, Array)) {
                    const std::string name = entry.get<std::string>();
                    const Binding binding  = Find(scope, name);
                    if (binding.readOnly) {
                        Fail("changes read-only field '" + name + "' in '" + pass.shader + "'");
                    }
                    if (Contains(pass.writes, binding.field) || Contains(pass.updates, binding.field)) {
                        Fail("lists field '" + name + "' twice in '" + pass.shader + "'");
                    }
                    targets.push_back(binding.field);
                }
            }

            static void CheckFields(const FilterPass &pass)
            {
                const std::string where = " in '" + pass.shader + "'";
                if (pass.writes.empty() && pass.updates.empty()) {
                    Fail("changes no field" + where);
                }
                if (pass.reads.size() > MaxFilterReads) {
                    Fail("reads more than " + std::to_string(MaxFilterReads) + " fields" + where);
                }
                if (std::ranges::any_of(pass.updates, [&](FilterFieldId field) { return Contains(pass.reads, field); })) {
                    Fail("both reads and updates one field" + where + "; an updated field is already readable");
                }
                if (Contains(pass.updates, FilterFieldId::Output)) {
                    Fail("updates Output in place" + where + "; use Writes");
                }
                if (Contains(pass.writes, FilterFieldId::Output) && pass.writes.size() + pass.updates.size() > 1) {
                    Fail("changes Output together with other fields" + where);
                }
            }

            static void CollectPasses(std::vector<FilterStep> &steps, std::vector<FilterPass *> &passes)
            {
                for (auto &step : steps) {
                    if (auto *pass = std::get_if<FilterPass>(&step.action)) {
                        passes.push_back(pass);
                    } else {
                        CollectPasses(std::get<FilterLoop>(step.action).steps, passes);
                    }
                }
            }

            inline static const nlohmann::json Object = nlohmann::json::object();
            inline static const nlohmann::json Array  = nlohmann::json::array();

            const inspector::CustomInspector &m_Inspector;
            FilterProgram m_Program;
            bool m_HasResolution = false;
        };
    } // namespace

    FilterProgram BuildFilterProgram(const nlohmann::json &runtime, const inspector::CustomInspector &inspector)
    {
        try {
            return ProgramBuilder(inspector).Build(runtime);
        } catch (const nlohmann::json::exception &error) {
            throw std::runtime_error(std::string("has a value of the wrong type: ") + error.what());
        }
    }

} // namespace tf3d::generators
