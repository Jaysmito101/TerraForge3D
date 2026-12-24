#pragma once

#include "Base/Base.h"
#include "Base/Texture2DStorage.h"
#include "Base/Texture3D.h"
#include "Renderer/RendererViewport.h"

#include <functional>

TF3D_FWD_DEC_CLASS(ApplicationState, tf3d::data)

namespace tf3d::renderer
{
    struct CloudSettings {
        uint64_t GetVolumeHash() const;

        bool enabled         = false;
        bool visible         = true;
        float coverage       = 0.5f;
        float extinction     = 1.0f;
        float size           = 1.0f;
        float bottom         = 0.0f;
        float top            = 1.0f;
        float extent         = 1.0f;
        float shadowStrength = 1.0f;
        glm::vec3 offset     = glm::vec3(0.0f);
    };

    struct CloudLighting {
        glm::vec3 toSun         = glm::vec3(0.0f, 1.0f, 0.0f);
        glm::vec3 sunIrradiance = glm::vec3(0.0f);
        float skyLightIntensity = 0.0f;
        uint32_t irradianceMap  = 0;
    };

    class CloudRenderer
    {
    public:
        explicit CloudRenderer(ApplicationState *appState);
        CloudRenderer(const CloudRenderer &)            = delete;
        CloudRenderer &operator=(const CloudRenderer &) = delete;

        void Update(const CloudSettings &settings, const glm::vec3 &toSun);
        void Render(RendererViewport *viewport, const CloudLighting &lighting,
                    const std::function<void(base::ShaderCore &)> &applyAtmosphere);
        void ApplyShadow(base::ShaderCore &shader, uint32_t textureSlot) const;
        void ReloadShaders();

    private:
        bool EnsureNoise();
        void UpdateTerrain(const glm::vec3 &toSun);
        void ApplyVolume(base::ShaderCore &shader, uint32_t textureSlot) const;

        ApplicationState *m_AppState = nullptr;
        std::optional<base::ComputeShader> m_NoiseShader;
        std::optional<base::ComputeShader> m_TerrainShader;
        std::optional<base::ComputeShader> m_ShadowShader;
        std::optional<base::ComputeShader> m_RenderShader;
        std::optional<base::ComputeShader> m_CompositeShader;
        base::Texture3D m_NoiseTexture;
        base::Texture2DStorage m_TerrainTexture;
        base::Texture2DStorage m_ShadowTexture;
        base::Texture2DStorage m_CloudTexture;
        base::Texture2DStorage m_DistanceTexture;
        CloudSettings m_Settings;
        glm::vec3 m_ToSun      = glm::vec3(0.0f, 1.0f, 0.0f);
        float m_TerrainSize    = 1.0f;
        uint64_t m_TerrainHash = 0;
        uint64_t m_ShadowHash  = 0;
        float m_ShadowHalfSize = 1.0f;
        bool m_ShadowReady     = false;
    };
} // namespace tf3d::renderer
