#pragma once

#include "Base/Base.h"
#include "Base/FrameBuffer.h"
#include "Base/Texture2DStorage.h"

TF3D_FWD_DEC_CLASS(ApplicationState, tf3d::data)

namespace tf3d::renderer
{
    class BloomRenderer
    {
    public:
        explicit BloomRenderer(ApplicationState *appState);

        uint32_t Render(const FrameBuffer &frameBuffer, float spread);
        void ReloadShaders();

    private:
        ApplicationState *m_AppState = nullptr;
        std::optional<base::ComputeShader> m_DownsampleShader;
        std::optional<base::ComputeShader> m_UpsampleShader;
        base::Texture2DStorage m_Texture;
    };
} // namespace tf3d::renderer
