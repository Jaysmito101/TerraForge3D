#pragma once

#include "Base/Base.h"
#include "Exporters/Serializer.h"
#include "Inspector/CustomInspector.h"
#include "Renderer/BloomRenderer.h"
#include "Renderer/RendererViewport.h"

TF3D_FWD_DEC_CLASS(ApplicationState, tf3d::data)

namespace tf3d::renderer
{
    class PostProcessor
    {
    public:
        explicit PostProcessor(ApplicationState *appState);

        void Render(RendererViewport *viewport, bool displayReferred);
        void ShowSettings();
        void ReloadShaders();

        void ApplyToneMapping(base::ShaderCore &shader) const;
        float GetExposure() const;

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

    private:
        ApplicationState *m_AppState = nullptr;
        inspector::CustomInspector m_Inspector;
        BloomRenderer m_Bloom;
        std::optional<base::ComputeShader> m_CompositeShader;
    };
} // namespace tf3d::renderer
