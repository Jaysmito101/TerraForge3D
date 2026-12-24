#pragma once

#include "Base/Base.h"
#include "Exporters/Serializer.h"
#include "Inspector/CustomInspector.h"
#include "Inspector/CustomInspectorSnapshot.h"

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

TF3D_FWD_DEC_CLASS(ComputeShader, tf3d::base)
TF3D_FWD_DEC_CLASS(ApplicationState, tf3d::data)

namespace tf3d::generators
{

    class BaseMaskGenerator
    {
    public:
        struct State {
            std::optional<inspector::CustomInspectorSnapshot> values;
            int runtimeMode = -1;

            State() = default;
            State(inspector::CustomInspectorSnapshot snapshot, int mode)
                : values(std::move(snapshot)),
                  runtimeMode(mode)
            {
            }
        };

        struct AlgorithmDefinition {
            std::string id;
            std::string label;
            std::string description;
            std::string shaderPath;
            std::string shaderSource;
            int selectionValue   = -1;
            int runtimeMode      = -1;
            bool usesTerrainMips = true;
        };

        explicit BaseMaskGenerator(tf3d::data::ApplicationState *state,
                                   std::string defaultTypeID = "None");
        ~BaseMaskGenerator();

        BaseMaskGenerator(const BaseMaskGenerator &)                = delete;
        BaseMaskGenerator &operator=(const BaseMaskGenerator &)     = delete;
        BaseMaskGenerator(BaseMaskGenerator &&) noexcept            = default;
        BaseMaskGenerator &operator=(BaseMaskGenerator &&) noexcept = default;

        bool ShowSettings();
        State GetState() const;
        SerializerNode Save() const;
        void Load(SerializerNode data);
        bool ValidateState(const SerializerNode &data) const;
        nlohmann::json GetSchema() const;
        bool SetTypeID(std::string_view typeID);
        bool IsNone() const;

        void ApplyToShader(const State &state, tf3d::base::ComputeShader &shader) const;

        inline bool IsAvailable() const
        {
            return m_MetadataLoaded && m_Inspector != nullptr && !m_ShaderTemplate.empty();
        }

        std::string BuildShaderSource(int runtimeMode, const std::string &imageFormat) const;

        bool UsesTerrainMips(int runtimeMode) const;

    private:
        bool LoadMetadata();
        bool LoadShaderModules(const std::string &baseShaderSource);
        int GetSelectedTypeIndex() const;
        int GetShaderModeForType(int typeIndex) const;
        int FindTypeIndexByID(const std::string &id) const;
        int FindTypeIndexByMode(int mode) const;

        tf3d::data::ApplicationState *m_AppState = nullptr;
        std::shared_ptr<inspector::CustomInspector> m_Inspector;
        std::vector<AlgorithmDefinition> m_Algorithms;
        std::string m_DefaultTypeID = "None";
        std::string m_ShaderTemplate;
        int m_SelectedAlgorithmIndex = -1;
        bool m_MetadataLoaded        = false;
    };

} // namespace tf3d::generators
