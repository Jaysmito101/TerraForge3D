#include "Renderer/BloomRenderer.h"

#include "Base/GLUtils.h"
#include "Data/ApplicationState.h"
#include "Data/ResourceManager.h"
#include "Profiler.h"

#include <algorithm>

namespace tf3d::renderer
{
    namespace
    {
        constexpr int32_t MaximumLevels     = 7;
        constexpr int32_t SmallestLevelSize = 8;

        int32_t GetLevelCount(int32_t size)
        {
            int32_t levels = 1;
            for (; size > SmallestLevelSize && levels < MaximumLevels; size >>= 1)
                ++levels;
            return levels;
        }
    } // namespace

    BloomRenderer::BloomRenderer(ApplicationState *appState)
        : m_AppState(appState)
    {
        ReloadShaders();
    }

    void BloomRenderer::ReloadShaders()
    {
        auto *resources    = m_AppState->resourceManager;
        m_DownsampleShader = resources->LoadComputeShader("post_process/bloom_downsample", true);
        m_UpsampleShader   = resources->LoadComputeShader("post_process/bloom_upsample", true);
    }

    uint32_t BloomRenderer::Render(const FrameBuffer &frameBuffer, float spread)
    {
        if (!m_DownsampleShader || !m_UpsampleShader)
            return 0;

        TF3D_PROFILE_GPU_SCOPE("renderer/post/bloom");
        const int32_t width    = std::max(frameBuffer.GetWidth() / 2, 1);
        const int32_t height   = std::max(frameBuffer.GetHeight() / 2, 1);
        const int32_t levels   = GetLevelCount(std::min(width, height));
        const auto dispatchFor = [&](int32_t level) { base::DispatchOver(std::max(width >> level, 1), std::max(height >> level, 1)); };

        m_Texture.Allocate(width, height, levels, GL_RGBA16F, GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR);

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, frameBuffer.GetColorTexture());
        m_DownsampleShader->Bind();
        m_DownsampleShader->SetUniform1i("u_Source", 0);
        for (int32_t level = 0; level < levels; ++level) {
            if (level == 1) {
                m_Texture.Bind(0);
            }
            m_Texture.BindImage(0, GL_WRITE_ONLY, GL_RGBA16F, level);
            m_DownsampleShader->SetUniform1i("u_SourceLevel", std::max(level - 1, 0));
            m_DownsampleShader->SetUniform1i("u_SuppressFireflies", level == 0 ? 1 : 0);
            dispatchFor(level);
        }

        m_Texture.Bind(0);
        m_UpsampleShader->Bind();
        m_UpsampleShader->SetUniform1i("u_Source", 0);
        m_UpsampleShader->SetUniform1f("u_Spread", spread);
        for (int32_t level = levels - 2; level >= 0; --level) {
            m_Texture.BindImage(0, GL_READ_WRITE, GL_RGBA16F, level);
            m_UpsampleShader->SetUniform1i("u_SourceLevel", level + 1);
            dispatchFor(level);
        }
        return m_Texture.GetRendererID();
    }
} // namespace tf3d::renderer
