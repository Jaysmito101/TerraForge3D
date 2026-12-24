#pragma once

#include "Base/Base.h"
#include "Base/Texture2DStorage.h"
#include "Base/TextureCubeStorage.h"
#include "Exporters/Serializer.h"
#include "Inspector/CustomInspector.h"
#include "Renderer/CloudRenderer.h"
#include "Renderer/RendererViewport.h"

TF3D_FWD_DEC_CLASS(ApplicationState, tf3d::data)
TF3D_FWD_DEC_CLASS(ShaderCore, tf3d::base)
TF3D_FWD_DEC_CLASS(PostProcessor, tf3d::renderer)
TF3D_FWD_DEC_CLASS(RendererLights, tf3d::renderer)

namespace tf3d::renderer
{
    enum class SkyMode {
        SkyMap = 0,
        Physical
    };

    enum class SkyBackdrop {
        Studio = 0,
        Sky
    };

    class RendererSky
    {
    public:
        RendererSky(ApplicationState *appState);
        ~RendererSky();

        void ShowSettings();
        void Render(RendererViewport *viewport, const PostProcessor &postProcessor, bool displayReferred);

        void Update(RendererLights &lights);
        void SetAtmosphereView(const glm::vec3 &cameraPosition, float terrainWorldSize,
                               float terrainMinimumHeight, float terrainMaximumHeight);
        void ApplyAtmosphere(base::ShaderCore &shader, uint32_t textureSlot) const;
        void RenderClouds(RendererViewport *viewport, const RendererLights &lights);

        inline exporters::SerializerNode Save() const
        {
            auto state = m_Inspector.SaveState();
            state->Set("SkyReady", IsSkyReady());
            return state;
        }

        bool Load(exporters::SerializerNode data);
        bool LoadSkyMap(const std::string &path);
        void ReloadShaders();

        inline nlohmann::json GetSettingsSchema() const
        {
            return m_Inspector.BuildSchema();
        }

        SkyMode GetMode() const;

        inline int32_t GetIrradianceMap() const
        {
            return static_cast<int32_t>(GetEnvironment().irradiance.GetRendererID());
        }
        inline int32_t GetSpecularMap() const
        {
            return static_cast<int32_t>(GetEnvironment().specular.GetRendererID());
        }
        inline int32_t GetBrdfLut() const
        {
            return static_cast<int32_t>(m_BrdfLutTexture.GetRendererID());
        }
        inline int32_t GetSkyboxMap() const
        {
            return static_cast<int32_t>(GetEnvironment().radiance.GetRendererID());
        }
        inline bool IsSkyReady() const
        {
            return GetEnvironment().ready;
        }
        inline uint64_t GetRevision() const
        {
            return m_Revision;
        }

    private:
        struct EnvironmentMaps {
            base::TextureCubeStorage radiance;
            base::TextureCubeStorage irradiance;
            base::TextureCubeStorage specular;
            bool ready = false;
        };

        inline const EnvironmentMaps &GetEnvironment() const
        {
            return GetMode() == SkyMode::Physical ? m_PhysicalSky : m_SkyMap;
        }

        static void AllocateEnvironment(EnvironmentMaps &maps, int32_t radianceSize, uint32_t radianceFormat,
                                        int32_t irradianceSize, int32_t specularSize);
        void FilterEnvironment(const EnvironmentMaps &maps, int32_t irradianceSamples,
                               float irradianceSourceLod, int32_t specularSamples);
        void BuildBrdfLut();
        bool IsStudioBackdrop() const;
        void ApplyBackdrop(base::ShaderCore &shader) const;
        CloudSettings GetCloudSettings(float terrainMinimumHeight, float terrainMaximumHeight) const;
        float GetSkyScale() const;
        bool LoadSkyboxTexture(const std::string &path);

    private:
        data::ApplicationState *m_AppState = nullptr;
        inspector::CustomInspector m_Inspector;
        std::optional<base::ComputeShader> m_EquirectToCube;
        std::optional<base::ComputeShader> m_SpecularMap;
        std::optional<base::ComputeShader> m_IrradianceMap;
        std::optional<base::ComputeShader> m_BrdfLut;
        std::optional<base::ComputeShader> m_PhysicalSkyShader;
        std::optional<base::GraphicsShader> m_SkyboxShader;
        std::unique_ptr<CloudRenderer> m_Clouds;
        base::Model *m_SkyboxModel = nullptr;
        base::Texture2DStorage m_BrdfLutTexture;
        EnvironmentMaps m_SkyMap;
        EnvironmentMaps m_PhysicalSky;
        uint64_t m_PhysicalSkyHash = 0;
        uint64_t m_Revision        = 0;

        glm::vec3 m_SunDirection     = glm::vec3(0.0f, -1.0f, 0.0f);
        glm::vec3 m_SunIrradiance    = glm::vec3(0.0f);
        float m_SunAngularRadius     = 0.0f;
        float m_AtmosphereWorldSize  = 1.0f;
        float m_AtmosphereBaseHeight = 0.0f;
        float m_HazeStartDistance    = 0.0f;
    };

} // namespace tf3d::renderer
