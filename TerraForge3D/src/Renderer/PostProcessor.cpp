#include "Renderer/PostProcessor.h"

#include "Base/GLUtils.h"
#include "Data/ApplicationState.h"
#include "Data/ResourceManager.h"
#include "Profiler.h"

#include <cmath>

namespace tf3d::renderer
{
    PostProcessor::PostProcessor(ApplicationState *appState)
        : m_AppState(appState), m_Bloom(appState)
    {
        m_Inspector.LoadConfig(appState, "PostProcess");
        ReloadShaders();
    }

    void PostProcessor::ReloadShaders()
    {
        m_Bloom.ReloadShaders();
        m_CompositeShader = m_AppState->resourceManager->LoadComputeShader("post_process/composite", true);
    }

    float PostProcessor::GetExposure() const
    {
        return std::exp2(m_Inspector.Root().Get<float>("Exposure", 0.0f));
    }

    void PostProcessor::ApplyToneMapping(base::ShaderCore &shader) const
    {
        const auto settings = m_Inspector.Root();
        shader.SetUniform1f("u_Exposure", GetExposure());
        shader.SetUniform1i("u_ToneMapper", settings.Get<int32_t>("ToneMapper", 0));
        shader.SetUniform1f("u_Contrast", settings.Get<float>("Contrast", 1.0f));
        shader.SetUniform1f("u_Saturation", settings.Get<float>("Saturation", 1.0f));

        const auto tone = settings.Scope("Tone");
        shader.SetUniform1f("u_BlackPoint", tone.Get<float>("BlackPoint", 0.0f));
        shader.SetUniform1f("u_WhitePoint", tone.Get<float>("WhitePoint", 1.0f));
        shader.SetUniform1f("u_Midtones", tone.Get<float>("Midtones", 1.0f));
        shader.SetUniform1f("u_Shadows", tone.Get<float>("Shadows", 0.0f));
        shader.SetUniform1f("u_Highlights", tone.Get<float>("Highlights", 0.0f));

        const auto color = settings.Scope("Color");
        shader.SetUniform1f("u_Temperature", color.Get<float>("Temperature", 0.0f));
        shader.SetUniform1f("u_Tint", color.Get<float>("Tint", 0.0f));
        shader.SetUniform1f("u_HueShift", glm::radians(color.Get<float>("HueShift", 0.0f)));
        shader.SetUniform1f("u_Vibrance", color.Get<float>("Vibrance", 0.0f));

        const auto balance = settings.Scope("ColorBalance");
        shader.SetUniform3f("u_Lift", balance.Get<glm::vec3>("Lift", glm::vec3(0.0f)));
        shader.SetUniform3f("u_Gamma", balance.Get<glm::vec3>("Gamma", glm::vec3(1.0f)));
        shader.SetUniform3f("u_Gain", balance.Get<glm::vec3>("Gain", glm::vec3(1.0f)));

        const auto split = settings.Scope("SplitToning");
        shader.SetUniform1f("u_SplitStrength", split.Get<float>("SplitStrength", 0.0f));
        shader.SetUniform1f("u_SplitBalance", split.Get<float>("SplitBalance", 0.0f));
        shader.SetUniform3f("u_ShadowTint", split.Get<glm::vec3>("ShadowTint", glm::vec3(1.0f)));
        shader.SetUniform3f("u_HighlightTint", split.Get<glm::vec3>("HighlightTint", glm::vec3(1.0f)));
    }

    void PostProcessor::Render(RendererViewport *viewport, bool displayReferred)
    {
        TF3D_PROFILE_SCOPE_DOMAIN("renderer/post", PerformanceMonitor::Domain::Renderer);
        if (!m_CompositeShader)
            return;

        const FrameBuffer &scene   = *viewport->GetFrameBuffer();
        const FrameBuffer &display = *viewport->GetDisplayBuffer();

        const auto bloom      = m_Inspector.Root().Scope("Bloom");
        float bloomIntensity  = !displayReferred && bloom.Get<bool>("BloomEnabled", true)
                                    ? bloom.Get<float>("BloomIntensity", 0.0f)
                                    : 0.0f;
        uint32_t bloomTexture = 0;
        if (bloomIntensity > 0.0f)
            bloomTexture = m_Bloom.Render(scene, bloom.Get<float>("BloomSpread", 0.7f));
        if (bloomTexture == 0)
            bloomIntensity = 0.0f;

        {
            TF3D_PROFILE_GPU_SCOPE("renderer/post/composite");
            base::BindTexture(0, GL_TEXTURE_2D, scene.GetColorTexture());
            base::BindTexture(1, GL_TEXTURE_2D, bloomTexture);
            glBindImageTexture(0, display.GetColorTexture(), 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA8);
            m_CompositeShader->Bind();
            m_CompositeShader->SetUniform1i("u_Scene", 0);
            m_CompositeShader->SetUniform1i("u_Bloom", 1);
            m_CompositeShader->SetUniform1f("u_BloomIntensity", bloomIntensity);
            m_CompositeShader->SetUniform1f("u_Vignette", m_Inspector.Root().Get<float>("Vignette", 0.0f));
            m_CompositeShader->SetUniform1f("u_EdgeBlur", m_Inspector.Root().Get<float>("EdgeBlur", 0.0f));
            m_CompositeShader->SetUniform1f("u_Grain", m_Inspector.Root().Get<float>("Grain", 0.0f));
            m_CompositeShader->SetUniform1i("u_DisplayReferred", displayReferred ? 1 : 0);
            ApplyToneMapping(*m_CompositeShader);
            base::DispatchOver(display.GetWidth(), display.GetHeight());
            glMemoryBarrier(GL_FRAMEBUFFER_BARRIER_BIT);
            m_CompositeShader->Unbind();
        }

        glBindImageTexture(0, 0, 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA8);
        glBindTexture(GL_TEXTURE_2D, 0);
        base::BindTexture(0, GL_TEXTURE_2D, 0);
    }

    void PostProcessor::ShowSettings()
    {
        m_Inspector.Render();
        if (m_Inspector.GetLastAction() == "ReloadPostProcessShaders")
            ReloadShaders();
    }
} // namespace tf3d::renderer
