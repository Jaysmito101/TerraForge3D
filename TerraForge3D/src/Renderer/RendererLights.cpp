#include "Renderer/RendererLights.h"
#include "Data/ApplicationState.h"
#include "UI/ImGuiComponents.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/constants.hpp>

namespace tf3d::renderer
{
    namespace
    {
        constexpr int32_t SunModeTimeOfDay = 1;
        constexpr float SunLatitude        = glm::radians(42.0f);
        constexpr float SunDeclination     = glm::radians(12.0f);
    } // namespace

    RendererLights::RendererLights(ApplicationState *appState)
    {
        m_Inspector.LoadConfig(appState, "Lights");
    }

    RendererLights::~RendererLights()
    {
    }

    glm::vec3 RendererLights::GetSunDirection() const
    {
        const auto sun = m_Inspector.Root().Scope("Sun");
        if (sun.Get<int32_t>("Mode", 0) != SunModeTimeOfDay)
            return sun.Get<glm::vec3>("Direction");

        const float hourAngle    = (sun.Get<float>("TimeOfDay", 12.0f) - 12.0f) / 12.0f * glm::pi<float>();
        const float sinElevation = std::sin(SunLatitude) * std::sin(SunDeclination) +
                                   std::cos(SunLatitude) * std::cos(SunDeclination) * std::cos(hourAngle);
        const float east  = -std::cos(SunDeclination) * std::sin(hourAngle);
        const float north = std::cos(SunLatitude) * std::sin(SunDeclination) -
                            std::sin(SunLatitude) * std::cos(SunDeclination) * std::cos(hourAngle);

        // World +X is east and -Z is north at zero heading.
        const float heading = glm::radians(sun.Get<float>("Heading", 0.0f));
        const glm::vec2 ground(east, -north);
        const glm::vec3 toSun(ground.x * std::cos(heading) - ground.y * std::sin(heading),
                              sinElevation,
                              ground.x * std::sin(heading) + ground.y * std::cos(heading));
        return -glm::normalize(toSun);
    }

    void RendererLights::ShowSettings()
    {
        m_Inspector.Render();
    }

} // namespace tf3d::renderer
