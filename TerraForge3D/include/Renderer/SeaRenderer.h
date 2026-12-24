#pragma once

#include "Base/FrameBuffer.h"
#include "Base/Texture2DStorage.h"
#include "Exporters/Serializer.h"
#include "Inspector/CustomInspector.h"
#include "Renderer/RendererBase.h"

#include <cstdint>

namespace tf3d::renderer
{

    class SeaRenderer : public RendererBase
    {
    public:
        explicit SeaRenderer(ApplicationState *appState);
        ~SeaRenderer() override;

        void Render(RendererViewport *viewport) override;
        void ShowSettings() override;

        inline exporters::SerializerNode Save() const
        {
            return m_Inspector.SaveState();
        }

        inline bool Load(exporters::SerializerNode data)
        {
            return m_Inspector.LoadState(data);
        }

        inline bool ResetSettings()
        {
            if (!m_Inspector.IsResetEnabled())
                return false;
            m_Inspector.Reset();
            return true;
        }

        inline nlohmann::json GetSettingsSchema() const
        {
            return m_Inspector.BuildSchema();
        }

        inline bool IsEnabled() const
        {
            return m_Inspector.Root().Get<bool>("Enabled");
        }

        float GetWorldSeaLevel() const;

    public:
        void ReloadShaders() override;

    private:
        void CopyScene(const FrameBuffer &frameBuffer);
        void BindUniforms(RendererViewport *viewport, float terrainWorldSize);

        void UpdateWaves();
        void UpdateShoreDistance(float terrainWorldSize);
        void UpdateShadow(float terrainWorldSize);
        float GetSeaLevel() const;
        float GetTerrainHeightOffset() const;

        inspector::CustomInspector m_Inspector;
        std::optional<base::ComputeShader> m_WaveShader;
        std::optional<base::ComputeShader> m_ShoreShader;
        std::optional<base::ComputeShader> m_ShadowShader;
        base::Texture2DStorage m_SceneColor;
        base::Texture2DStorage m_SceneDepth;
        base::Texture2DStorage m_WaveTexture;
        base::Texture2DStorage m_ShoreTexture;
        base::Texture2DStorage m_ShadowTexture;
        base::Texture2DStorage m_FloodTexture[2];
        uint32_t m_Vao        = 0;
        uint64_t m_ShoreHash  = 0;
        uint64_t m_ShadowHash = 0;
        float m_ElapsedTime   = 0.0f;
    };

} // namespace tf3d::renderer
