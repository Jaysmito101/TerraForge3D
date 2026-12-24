#include "Renderer/RendererSky.h"
#include "Base/Base.h"
#include "Base/GLUtils.h"
#include "Data/ApplicationState.h"
#include "Data/ResourceManager.h"
#include "Profiler.h"
#include "Renderer/PostProcessor.h"
#include "Renderer/RendererLights.h"
#include "UI/ImGuiComponents.h"
#include "Utils/Utils.h"

#include "stb/stb_image.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/type_ptr.hpp>

namespace tf3d::renderer
{

    namespace
    {
        bool IsValidPowerOfTwo(int32_t value, int32_t minimum, int32_t maximum)
        {
            return value >= minimum && value <= maximum && (value & (value - 1)) == 0;
        }

        constexpr int32_t PhysicalRadianceSize      = 256;
        constexpr int32_t PhysicalIrradianceSize    = 32;
        constexpr int32_t PhysicalSpecularSize      = 128;
        constexpr int32_t PhysicalIrradianceSamples = 512;
        constexpr int32_t PhysicalSpecularSamples   = 96;
        constexpr float PhysicalIrradianceSourceLod = 4.0f;
        constexpr float ReferenceSkyLightIntensity  = 0.24f;

        void Dispatch(int32_t size, int32_t layers)
        {
            glDispatchCompute((size + 15) / 16, (size + 15) / 16, layers);
            TF3D_PROFILE_COUNTER_DOMAIN("gpu/dispatches", 1.0, PerformanceMonitor::Domain::Gpu);
        }

        glm::vec3 GetDirectTransmittance(float sinElevation, float turbidity)
        {
            const float elevation = std::max(glm::degrees(std::asin(std::clamp(sinElevation, -1.0f, 1.0f))), -1.0f);
            const float airMass   = 1.0f / (std::max(sinElevation, 0.0f) + 0.50572f * std::pow(elevation + 6.07995f, -1.6364f));
            const glm::vec3 opticalDepth =
                glm::vec3(0.0464f, 0.1085f, 0.2648f) + glm::vec3(0.0053f * turbidity) + glm::vec3(0.0098f, 0.0282f, 0.0013f);
            return glm::exp(-opticalDepth * airMass);
        }
    } // namespace

    RendererSky::RendererSky(ApplicationState *appState)
    {
        m_AppState = appState;
        m_Inspector.LoadConfig(appState, "Sky");
        m_SkyboxModel = new Model("Skybox");
        m_SkyboxModel->mesh->GenerateCube();
        m_SkyboxModel->mesh->RecalculateNormals();
        m_SkyboxModel->SetupMeshOnGPU();
        m_SkyboxModel->UploadToGPU();
        m_Clouds = std::make_unique<CloudRenderer>(appState);
        ReloadShaders();
        BuildBrdfLut();

        LoadSkyboxTexture(m_AppState->constants.texturesDir + PATH_SEPARATOR "default_sky.hdr");
    }

    RendererSky::~RendererSky()
    {
        delete m_SkyboxModel;
    }

    SkyMode RendererSky::GetMode() const
    {
        return m_Inspector.Root().Get<int32_t>("SkyMode", 0) == static_cast<int32_t>(SkyMode::Physical)
                   ? SkyMode::Physical
                   : SkyMode::SkyMap;
    }

    float RendererSky::GetSkyScale() const
    {
        const float brightness = m_Inspector.Root().Get<float>("BackgroundBrightness", 1.0f);
        return GetMode() == SkyMode::Physical ? brightness * ReferenceSkyLightIntensity : brightness;
    }

    bool RendererSky::IsStudioBackdrop() const
    {
        return m_Inspector.Root().Get<int32_t>("Backdrop", 0) == static_cast<int32_t>(SkyBackdrop::Studio);
    }

    void RendererSky::ApplyBackdrop(base::ShaderCore &shader) const
    {
        shader.SetUniform1i("u_StudioBackdrop", IsStudioBackdrop() ? 1 : 0);
        shader.SetUniform3f("u_StudioColor", m_Inspector.Root().Get<glm::vec3>("StudioColor", glm::vec3(0.02f)));
    }

    CloudSettings RendererSky::GetCloudSettings(float terrainMinimumHeight, float terrainMaximumHeight) const
    {
        const auto clouds = m_Inspector.Root().Scope("Clouds");
        const float drift = static_cast<float>(glfwGetTime()) * clouds.Get<float>("CloudSpeed", 0.0f) * m_AtmosphereWorldSize;
        const float seed  = static_cast<float>(clouds.Get<int32_t>("CloudSeed", 0));
        CloudSettings settings;
        settings.enabled        = clouds.Get<bool>("CloudsEnabled", false);
        settings.visible        = clouds.Get<bool>("CloudsVisible", true);
        settings.coverage       = clouds.Get<float>("CloudCoverage", 0.5f);
        settings.extinction     = clouds.Get<float>("CloudDensity", 1.0f) * 40.0f / m_AtmosphereWorldSize;
        settings.size           = std::max(clouds.Get<float>("CloudSize", 0.3f), 0.01f) * m_AtmosphereWorldSize;
        settings.bottom         = glm::mix(terrainMinimumHeight, terrainMaximumHeight, clouds.Get<float>("CloudAltitude", 1.0f));
        settings.top            = settings.bottom + std::max(clouds.Get<float>("CloudThickness", 0.1f), 0.005f) * m_AtmosphereWorldSize;
        settings.extent         = std::max(clouds.Get<float>("CloudExtent", 1.0f), 0.1f) * m_AtmosphereWorldSize;
        settings.shadowStrength = clouds.Get<float>("CloudShadowStrength", 1.0f);
        settings.offset         = glm::vec3(drift, 0.0f, drift * 0.35f) + glm::fract(glm::vec3(0.618034f, 0.754878f, 0.569840f) * seed) * settings.size * 4.0f;
        return settings;
    }

    void RendererSky::AllocateEnvironment(EnvironmentMaps &maps, int32_t radianceSize, uint32_t radianceFormat,
                                          int32_t irradianceSize, int32_t specularSize)
    {
        maps.ready = false;
        maps.radiance.Allocate(radianceSize, base::GetMipLevelCount(radianceSize), radianceFormat);
        maps.irradiance.Allocate(irradianceSize, 1, GL_RGBA32F);
        maps.specular.Allocate(specularSize, base::GetMipLevelCount(specularSize), GL_RGBA32F);
    }

    void RendererSky::BuildBrdfLut()
    {
        if (!m_BrdfLut || m_BrdfLutTexture.IsValid())
            return;
        TF3D_PROFILE_GPU_SCOPE("renderer/sky/brdf");
        constexpr int32_t brdfLutSize = 256;
        m_BrdfLutTexture.Allocate(brdfLutSize, brdfLutSize, 1, GL_RG16F, GL_LINEAR, GL_LINEAR);
        m_BrdfLut->Bind();
        m_BrdfLutTexture.BindImage(0, GL_WRITE_ONLY, GL_RG16F);
        Dispatch(brdfLutSize, 1);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
    }

    void RendererSky::FilterEnvironment(const EnvironmentMaps &maps, int32_t irradianceSamples,
                                        float irradianceSourceLod, int32_t specularSamples)
    {
        {
            TF3D_PROFILE_GPU_SCOPE("renderer/sky/specular");
            const int32_t levels = maps.specular.GetMipLevels();
            m_SpecularMap->Bind();
            maps.radiance.Bind(0);
            m_SpecularMap->SetUniform1i("inputTexture", 0);
            m_SpecularMap->SetUniform1i("u_SampleCount", specularSamples);
            for (int32_t mip = 0; mip < levels; ++mip) {
                maps.specular.BindImage(1, GL_WRITE_ONLY, mip);
                m_SpecularMap->SetUniform1f("roughness", levels > 1 ? static_cast<float>(mip) / static_cast<float>(levels - 1) : 0.0f);
                Dispatch(maps.specular.GetSize() >> mip, 6);
            }
        }
        {
            TF3D_PROFILE_GPU_SCOPE("renderer/sky/irradiance");
            maps.irradiance.BindImage(0, GL_READ_WRITE);
            m_IrradianceMap->Bind();
            m_IrradianceMap->SetUniform1i("u_InputTexture", 0);
            m_IrradianceMap->SetUniform1i("u_SampleCount", irradianceSamples);
            m_IrradianceMap->SetUniform1f("u_SourceLod", irradianceSourceLod);
            Dispatch(maps.irradiance.GetSize(), 6);
        }
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
        ++m_Revision;
    }

    void RendererSky::Update(RendererLights &lights)
    {
        TF3D_PROFILE_SCOPE_DOMAIN("renderer/sky/update", PerformanceMonitor::Domain::Renderer);
        const glm::vec3 direction = lights.GetSunDirection();
        const float length        = glm::length(direction);
        m_SunDirection            = length > 0.000001f ? direction / length : glm::vec3(0.0f, -1.0f, 0.0f);
        m_SunAngularRadius        = lights.GetSunAngularRadius();
        if (GetMode() != SkyMode::Physical) {
            lights.SetAtmosphereTransmittance(glm::vec3(1.0f));
            m_SunIrradiance = lights.GetSunColor() * lights.GetSunIntensity();
            return;
        }

        const glm::vec3 toSun = -m_SunDirection;
        const float turbidity = m_Inspector.Root().Scope("PhysicalSky").Get<float>("Turbidity", 1.0f);
        const float horizon   = glm::smoothstep(-0.015f, 0.03f, toSun.y);
        lights.SetAtmosphereTransmittance(
            GetDirectTransmittance(toSun.y, turbidity) / GetDirectTransmittance(1.0f, turbidity) * horizon);
        m_SunIrradiance = lights.GetSunColor() * lights.GetSunIntensity();

        const glm::vec3 topIrradiance = lights.GetUnfilteredSunColor() * lights.GetSunIntensity() / ReferenceSkyLightIntensity;
        uint64_t hash                 = 14695981039346656037ull;
        for (float value : {toSun.x, toSun.y, toSun.z, topIrradiance.x, topIrradiance.y, topIrradiance.z, turbidity})
            HashCombine64(hash, QuantizeFloatForHash(value));
        if (m_PhysicalSky.ready && hash == m_PhysicalSkyHash)
            return;
        if (!m_PhysicalSkyShader || !m_SpecularMap || !m_IrradianceMap)
            return;

        if (!m_PhysicalSky.radiance.IsValid())
            AllocateEnvironment(m_PhysicalSky, PhysicalRadianceSize, GL_RGBA16F, PhysicalIrradianceSize, PhysicalSpecularSize);
        {
            TF3D_PROFILE_GPU_SCOPE("renderer/sky/physical");
            m_PhysicalSkyShader->Bind();
            m_PhysicalSkyShader->SetUniform3f("u_ToSun", toSun);
            m_PhysicalSkyShader->SetUniform3f("u_SunIrradiance", topIrradiance);
            m_PhysicalSkyShader->SetUniform1f("u_Turbidity", turbidity);
            m_PhysicalSkyShader->SetUniform3f("u_GroundAlbedo", 0.22f, 0.24f, 0.27f);
            m_PhysicalSky.radiance.BindImage(0, GL_WRITE_ONLY);
            Dispatch(PhysicalRadianceSize, 6);
            glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_UPDATE_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
            m_PhysicalSky.radiance.Bind(0);
            glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
            glMemoryBarrier(GL_TEXTURE_UPDATE_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
        }
        FilterEnvironment(m_PhysicalSky, PhysicalIrradianceSamples, PhysicalIrradianceSourceLod, PhysicalSpecularSamples);
        glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
        m_PhysicalSkyHash   = hash;
        m_PhysicalSky.ready = true;
    }

    void RendererSky::SetAtmosphereView(const glm::vec3 &cameraPosition, float terrainWorldSize,
                                        float terrainMinimumHeight, float terrainMaximumHeight)
    {
        const glm::vec3 minimum(-0.5f * terrainWorldSize, terrainMinimumHeight, -0.5f * terrainWorldSize);
        const glm::vec3 maximum(0.5f * terrainWorldSize, terrainMaximumHeight, 0.5f * terrainWorldSize);
        m_AtmosphereWorldSize  = terrainWorldSize;
        m_AtmosphereBaseHeight = terrainMinimumHeight;
        m_HazeStartDistance    = glm::distance(cameraPosition, glm::clamp(cameraPosition, minimum, maximum));
        m_Clouds->Update(GetCloudSettings(terrainMinimumHeight, terrainMaximumHeight), -m_SunDirection);
    }

    void RendererSky::RenderClouds(RendererViewport *viewport, const RendererLights &lights)
    {
        CloudLighting lighting;
        lighting.toSun             = -m_SunDirection;
        lighting.sunIrradiance     = m_SunIrradiance;
        lighting.skyLightIntensity = lights.IsSkyLightEnabled() && IsSkyReady() ? lights.GetSkyLightIntensity() : 0.0f;
        lighting.irradianceMap     = GetEnvironment().irradiance.GetRendererID();
        m_Clouds->Render(viewport, lighting, [this](base::ShaderCore &shader) { ApplyAtmosphere(shader, 11); });
    }

    void RendererSky::ApplyAtmosphere(base::ShaderCore &shader, uint32_t textureSlot) const
    {
        const auto haze   = m_Inspector.Root().Scope("Haze");
        const auto &maps  = GetEnvironment();
        const bool enable = maps.ready && haze.Get<bool>("HazeEnabled", true);

        maps.radiance.Bind(textureSlot);
        shader.SetUniform1i("u_AtmosphereSky", static_cast<int32_t>(textureSlot));
        shader.SetUniform1f("u_AtmosphereSkyLod", GetMode() == SkyMode::Physical ? 2.0f : std::max(static_cast<float>(maps.radiance.GetMipLevels()) - 4.0f, 0.0f));
        shader.SetUniform1f("u_AtmosphereSkyScale", GetSkyScale());
        shader.SetUniform1f("u_AtmosphereWorldSize", m_AtmosphereWorldSize);
        shader.SetUniform1f("u_HazeDensity", enable ? haze.Get<float>("HazeDensity", 0.0f) : 0.0f);
        shader.SetUniform1f("u_HazeStartDistance", m_HazeStartDistance);
        shader.SetUniform1f("u_MistDensity", enable ? haze.Get<float>("MistDensity", 0.0f) : 0.0f);
        shader.SetUniform1f("u_MistHeight", std::max(haze.Get<float>("MistHeight", 0.05f), 0.001f) * m_AtmosphereWorldSize);
        shader.SetUniform1f("u_MistBaseHeight", m_AtmosphereBaseHeight);

        ApplyBackdrop(shader);
        m_Clouds->ApplyShadow(shader, textureSlot + 1);
    }

    void RendererSky::ShowSettings()
    {
        ImGui::Text("Is Sky Ready : %s", IsSkyReady() ? "Yes" : "No");
        const auto previousState = m_Inspector.SaveState();
        m_Inspector.Render();

        const std::string action = m_Inspector.GetLastAction();
        if (action == "LoadSkyMap") {
            auto path = ShowOpenFileDialog("*.hdr");
            if (path.size() > 3)
                LoadSkyMap(path);
        }
        if (action == "ReloadShaders")
            ReloadShaders();

        const std::string changedVariable = m_Inspector.GetLastChangedVariable();
        if (changedVariable == "SkyboxSize" || changedVariable == "IrradianceMapSize") {
            const std::string path = m_Inspector.Root().Get<std::string>("SkyMapPath");
            if (!path.empty() && !LoadSkyboxTexture(path))
                m_Inspector.LoadState(previousState);
        }
    }

    void RendererSky::Render(RendererViewport *viewport, const PostProcessor &postProcessor, bool displayReferred)
    {
        TF3D_PROFILE_SCOPE_DOMAIN("renderer/sky/draw", PerformanceMonitor::Domain::Renderer);
        const auto &maps = GetEnvironment();
        if (!maps.ready || !m_SkyboxShader || (!IsStudioBackdrop() && !m_Inspector.Root().Get<bool>("RenderSky", true)))
            return;
        glDisable(GL_DEPTH_TEST);
        m_SkyboxShader->Bind();
        maps.radiance.Bind(0);
        const glm::mat4 mpv = viewport->GetCamera().GetProjectionMatrix() * glm::mat4(glm::mat3(viewport->GetCamera().GetViewMatrix()));
        m_SkyboxShader->SetUniform1i("u_Skybox", 0);
        m_SkyboxShader->SetUniformMat4("u_MPV", mpv);
        m_SkyboxShader->SetUniform1f("u_SkyScale", GetSkyScale());
        ApplyBackdrop(*m_SkyboxShader);
        m_SkyboxShader->SetUniform1i("u_DrawSunDisc", GetMode() == SkyMode::Physical ? 1 : 0);
        m_SkyboxShader->SetUniform3f("u_ToSun", -m_SunDirection);
        m_SkyboxShader->SetUniform3f("u_SunRadiance", m_SunIrradiance * 40.0f);
        m_SkyboxShader->SetUniform1f("u_SunAngularRadius", std::max(m_SunAngularRadius, 0.0047f));
        m_SkyboxShader->SetUniform1i("u_DisplayReferred", displayReferred ? 1 : 0);
        postProcessor.ApplyToneMapping(*m_SkyboxShader);
        {
            TF3D_PROFILE_GPU_SCOPE("renderer/sky/draw/gpu");
            m_SkyboxModel->Render();
            TF3D_PROFILE_COUNTER_DOMAIN("gpu/draw-calls", 1.0, PerformanceMonitor::Domain::Gpu);
        }
        glEnable(GL_DEPTH_TEST);
    }

    void RendererSky::ReloadShaders()
    {
        m_EquirectToCube    = m_AppState->resourceManager->LoadComputeShader("equirect_to_cube/compute", true);
        m_SpecularMap       = m_AppState->resourceManager->LoadComputeShader("sky_specular_map/compute", true);
        m_IrradianceMap     = m_AppState->resourceManager->LoadComputeShader("sky_irradiance_map/compute", true);
        m_BrdfLut           = m_AppState->resourceManager->LoadComputeShader("sky_brdf_lut/compute", true);
        m_PhysicalSkyShader = m_AppState->resourceManager->LoadComputeShader("physical_sky/compute", true);
        m_SkyboxShader      = m_AppState->resourceManager->LoadGraphicsShader("skybox", true);
        m_PhysicalSkyHash   = 0;
        m_Clouds->ReloadShaders();
    }

    // From : https://github.com/Nadrin/PBR/blob/master/src/opengl.cpp
    bool RendererSky::LoadSkyboxTexture(const std::string &path)
    {
        TF3D_PROFILE_SCOPE_DOMAIN("renderer/sky/load", PerformanceMonitor::Domain::Resource);
        if (path.size() < 3)
            return false;
        const int32_t skyboxSize        = m_Inspector.Root().Get<int32_t>("SkyboxSize", 512);
        const int32_t irradianceMapSize = m_Inspector.Root().Get<int32_t>("IrradianceMapSize", 32);
        if (!IsValidPowerOfTwo(skyboxSize, 64, 4096) ||
            !IsValidPowerOfTwo(irradianceMapSize, 16, 256)) {
            TF3D_LOG_ERROR("Invalid renderer sky map sizes: SkyboxSize={}, IrradianceMapSize={}",
                           skyboxSize, irradianceMapSize);
            return false;
        }
        TF3D_LOG_DEBUG("Loading skybox texture '{}'", path);

        int32_t skyboxTextureEquirectWidth = 0, skyboxTextureEquirectHeight = 0;
        int32_t skyboxTextureEquirectChannels        = 0;
        const bool isHDR                             = stbi_is_hdr(path.c_str()) != 0;
        float *skyboxTextureEquirectFloatData        = nullptr;
        unsigned char *skyboxTextureEquirectByteData = nullptr;
        if (isHDR) {
            skyboxTextureEquirectFloatData = stbi_loadf(path.c_str(), &skyboxTextureEquirectWidth, &skyboxTextureEquirectHeight, &skyboxTextureEquirectChannels, 4);
        } else {
            skyboxTextureEquirectByteData = stbi_load(path.c_str(), &skyboxTextureEquirectWidth, &skyboxTextureEquirectHeight, &skyboxTextureEquirectChannels, 3);
        }
        void *skyboxTextureEquirectData = isHDR
                                              ? static_cast<void *>(skyboxTextureEquirectFloatData)
                                              : static_cast<void *>(skyboxTextureEquirectByteData);
        if (!skyboxTextureEquirectData) {
            TF3D_LOG_ERROR("Failed to load skybox texture '{}'", path);
            return false;
        }
        TF3D_LOG_DEBUG("Loaded {} skybox texture '{}' ({}x{}, {} channels)", isHDR ? "floating-point HDR" : "8-bit LDR", path, skyboxTextureEquirectWidth, skyboxTextureEquirectHeight, skyboxTextureEquirectChannels);
        uint32_t skyboxTextureEquirect = -1;
        glGenTextures(1, &skyboxTextureEquirect);
        glBindTexture(GL_TEXTURE_2D, skyboxTextureEquirect);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        if (isHDR) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, skyboxTextureEquirectWidth, skyboxTextureEquirectHeight, 0, GL_RGBA, GL_FLOAT, skyboxTextureEquirectData);
        } else {
            // Decode 8-bit maps to linear light like every other scene color.
            glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8, skyboxTextureEquirectWidth, skyboxTextureEquirectHeight, 0, GL_RGB, GL_UNSIGNED_BYTE, skyboxTextureEquirectData);
        }
        stbi_image_free(skyboxTextureEquirectData);

        AllocateEnvironment(m_SkyMap, skyboxSize, GL_RGBA32F, irradianceMapSize, std::min(skyboxSize, 256));
        {
            TF3D_PROFILE_GPU_SCOPE("renderer/sky/equirect-to-cube");
            m_SkyMap.radiance.BindImage(0, GL_READ_WRITE);
            m_EquirectToCube->Bind();
            base::BindTexture(1, GL_TEXTURE_2D, skyboxTextureEquirect);
            m_EquirectToCube->SetUniform1i("u_InputTexture", 1);
            Dispatch(skyboxSize, 6);
            glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT |
                            GL_TEXTURE_UPDATE_BARRIER_BIT |
                            GL_TEXTURE_FETCH_BARRIER_BIT);
            m_SkyMap.radiance.Bind(0);
            glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
            TF3D_PROFILE_COUNTER_DOMAIN("gpu/mipmap-generations", 1.0, PerformanceMonitor::Domain::Gpu);
            glMemoryBarrier(GL_TEXTURE_UPDATE_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
        }

        glDeleteTextures(1, &skyboxTextureEquirect);
        FilterEnvironment(m_SkyMap, 64 * 1024, 0.0f, 1024);

        {
            TF3D_PROFILE_SCOPE_DOMAIN("renderer/sky/finish", PerformanceMonitor::Domain::Wait);
            glFinish();
        }

        m_Inspector.Root().Set("SkyMapPath", path);
        m_SkyMap.ready = true;
        return true;
    }

    bool RendererSky::LoadSkyMap(const std::string &path)
    {
        if (!LoadSkyboxTexture(path))
            return false;
        m_Inspector.Root().Set("SkyMode", static_cast<int32_t>(SkyMode::SkyMap));
        return m_Inspector.Root().Set("SkyMapPath", path);
    }

    bool RendererSky::Load(exporters::SerializerNode data)
    {
        if (!data) {
            TF3D_LOG_ERROR("Cannot load renderer sky settings from an empty serializer node");
            return false;
        }

        nlohmann::json stateJson = data->ToJson();
        stateJson.erase("SkyReady");
        const auto state         = exporters::CreateSerializerNodeFromJson(stateJson);
        const auto previousState = m_Inspector.SaveState();
        if (!m_Inspector.LoadState(state)) {
            m_Inspector.LoadState(previousState);
            return false;
        }

        const std::string previousPath          = previousState->Get<std::string>("SkyMapPath", "");
        const int32_t previousSkyboxSize        = previousState->Get<int32_t>("SkyboxSize", 512);
        const int32_t previousIrradianceMapSize = previousState->Get<int32_t>("IrradianceMapSize", 32);
        const std::string path                  = m_Inspector.Root().Get<std::string>("SkyMapPath");
        const int32_t skyboxSize                = m_Inspector.Root().Get<int32_t>("SkyboxSize");
        const int32_t irradianceMapSize         = m_Inspector.Root().Get<int32_t>("IrradianceMapSize");
        if (!IsValidPowerOfTwo(skyboxSize, 64, 4096) ||
            !IsValidPowerOfTwo(irradianceMapSize, 16, 256)) {
            TF3D_LOG_ERROR("Invalid renderer sky map sizes: SkyboxSize={}, IrradianceMapSize={}",
                           skyboxSize, irradianceMapSize);
            m_Inspector.LoadState(previousState);
            return false;
        }

        const bool requiresReload = path != previousPath ||
                                    skyboxSize != previousSkyboxSize ||
                                    irradianceMapSize != previousIrradianceMapSize;
        if (requiresReload) {
            if (path.empty()) {
                TF3D_LOG_ERROR("Cannot reload renderer sky without a sky map path");
                m_Inspector.LoadState(previousState);
                return false;
            }
            if (!LoadSkyboxTexture(path)) {
                m_Inspector.LoadState(previousState);
                return false;
            }
            if (path != previousPath && m_Inspector.Root().Get<int32_t>("SkyMode", 0) == previousState->Get<int32_t>("SkyMode", 0))
                m_Inspector.Root().Set("SkyMode", static_cast<int32_t>(SkyMode::SkyMap));
        }

        return true;
    }
} // namespace tf3d::renderer
