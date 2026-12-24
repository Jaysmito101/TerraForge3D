#pragma once

#include "Base/Base.h"
#include "Generators/GenerationWorker.h"

#include <cstdint>
#include <mutex>
#include <optional>

TF3D_FWD_DEC_CLASS(ApplicationState, tf3d::data)
TF3D_FWD_DEC_CLASS(ComputeShader, tf3d::base)
TF3D_FWD_DEC_CLASS(HeightfieldPyramid, tf3d::generators)

namespace tf3d::renderer
{
    class HeightfieldGICache
    {
    public:
        explicit HeightfieldGICache(ApplicationState *appState);
        ~HeightfieldGICache();

        bool Update(HeightfieldPyramid *heightPyramid, uint64_t terrainRevision,
                    float terrainWorldSize, const glm::vec3 &sunDirection,
                    const glm::vec3 &sunColor, float sunIntensity,
                    bool hasSkyLight, float skyLightIntensity,
                    int32_t skyRadianceRendererID, int32_t skyIrradianceRendererID,
                    uint64_t skyRevision, const glm::vec3 &terrainAlbedo,
                    bool hasTerrainSelfShadow, int32_t terrainSelfShadowRendererID,
                    int32_t resolution, int32_t targetSamples, int32_t samplesPerDispatch);
        void Bind(uint32_t textureSlot) const;
        void SetEnabled(bool enabled);

        inline uint32_t GetRendererID() const
        {
            return m_Textures.published;
        }
        inline int32_t GetResolution() const
        {
            return m_Textures.resolution;
        }
        inline int32_t GetAccumulatedSamples() const
        {
            return m_Progress.accumulatedSamples;
        }
        inline int32_t GetTargetSamples() const
        {
            return m_Progress.targetSamples;
        }
        inline float GetProgress() const
        {
            return m_Progress.targetSamples > 0
                       ? std::clamp(static_cast<float>(m_Progress.accumulatedSamples) / static_cast<float>(m_Progress.targetSamples), 0.0f, 1.0f)
                       : 0.0f;
        }
        inline bool IsReady() const
        {
            return m_IsReady;
        }
        inline bool IsEnabled() const
        {
            return m_Enabled;
        }

    private:
        struct WorkParameters {
            uint64_t GetInputHash() const;

            HeightfieldPyramid *heightPyramid   = nullptr;
            uint64_t terrainRevision            = 0;
            float terrainWorldSize              = 0.0f;
            glm::vec3 terrainAlbedo             = glm::vec3(0.0f);
            bool hasTerrainSelfShadow           = false;
            int32_t terrainSelfShadowRendererID = -1;

            glm::vec3 sunDirection = glm::vec3(0.0f);
            glm::vec3 sunColor     = glm::vec3(0.0f);
            float sunIntensity     = 0.0f;

            bool hasSkyLight                = false;
            float skyLightIntensity         = 0.0f;
            int32_t skyRadianceRendererID   = -1;
            int32_t skyIrradianceRendererID = -1;
            uint64_t skyRevision            = 0;

            int32_t sampleStart         = 0;
            int32_t samplesThisDispatch = 0;
            int32_t targetSamples       = 0;
            bool resetAccumulation      = false;

            uint32_t outputRendererID = 0;
            int32_t outputResolution  = 0;
        };

        struct Textures {
            uint32_t accumulation = 0;
            uint32_t raw          = 0;
            uint32_t working      = 0;
            uint32_t published    = 0;
            int32_t resolution    = 0;
        };

        struct Progress {
            int32_t accumulatedSamples = 0;
            int32_t targetSamples      = 0;
            bool resetPending          = true;
        };

        struct WorkState {
            std::mutex mutex;
            WorkParameters pending;
            WorkParameters completed;
            bool isPending  = false;
            bool isComplete = false;
        };

        void EnsureTextures(int32_t resolution);
        void ReleaseTextures();
        void RunWorkerBuild();
        void PollWorkerCompletion();
        bool InputsMatch(const WorkParameters &parameters) const;

        ApplicationState *m_AppState = nullptr;
        std::optional<ComputeShader> m_Shader;
        std::optional<ComputeShader> m_FilterShader;
        std::unique_ptr<generators::GenerationWorker> m_Worker;

        Textures m_Textures;
        Progress m_Progress;
        WorkState m_Work;
        std::optional<uint64_t> m_InputHash;

        bool m_Enabled            = false;
        bool m_IsReady            = false;
        bool m_HasPublishedOutput = false;
    };
} // namespace tf3d::renderer
