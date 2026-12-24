#pragma once

#include "Base/Base.h"
#include "Exporters/Serializer.h"
#include "Inspector/CustomInspector.h"

TF3D_FWD_DEC_CLASS(ApplicationState, tf3d::data)

namespace tf3d::renderer
{
    class RendererLights
    {
    public:
        RendererLights(ApplicationState *appState);
        ~RendererLights();

        void ShowSettings();

        inline exporters::SerializerNode Save() const
        {
            return m_Inspector.SaveState();
        }

        inline bool Load(exporters::SerializerNode data)
        {
            return m_Inspector.LoadState(data);
        }

        inline nlohmann::json GetSettingsSchema() const
        {
            return m_Inspector.BuildSchema();
        }

        inline bool IsSkyLightEnabled() const
        {
            return m_Inspector.Root().Get<bool>("UseSkyLight");
        }

        inline float GetSkyLightIntensity() const
        {
            return m_Inspector.Root().Get<float>("SkyLightIntensity");
        }

        inline std::string GetSunName() const
        {
            return m_Inspector.Root().Scope("Sun").Get<std::string>("Name");
        }

        glm::vec3 GetSunDirection() const;

        inline glm::vec3 GetSunColor() const
        {
            return GetUnfilteredSunColor() * m_AtmosphereTransmittance;
        }

        inline glm::vec3 GetUnfilteredSunColor() const
        {
            return m_Inspector.Root().Scope("Sun").Get<glm::vec3>("Color");
        }

        inline void SetAtmosphereTransmittance(const glm::vec3 &transmittance)
        {
            m_AtmosphereTransmittance = transmittance;
        }

        inline float GetSunAngularRadius() const
        {
            return glm::radians(std::max(m_Inspector.Root().Scope("Sun").Get<float>("AngularSize"), 0.0f)) * 0.5f;
        }

        inline float GetSunIntensity() const
        {
            return m_Inspector.Root().Scope("Sun").Get<float>("Intensity");
        }

    private:
        inspector::CustomInspector m_Inspector;
        glm::vec3 m_AtmosphereTransmittance = glm::vec3(1.0f);
    };

} // namespace tf3d::renderer
