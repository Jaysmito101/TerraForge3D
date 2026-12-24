#include "Generators/Masks/MaskRasterizer.h"

#include "Data/ApplicationState.h"
#include "Data/ResourceManager.h"
#include "Generators/Masks/BaseMaskGenerator.h"
#include "Profiler.h"
#include "Utils/Utils.h"

#include <glm/common.hpp>

#include <algorithm>
#include <mutex>

namespace tf3d::generators
{

    namespace
    {
        std::shared_ptr<tf3d::base::ComputeShader> AcquireMaskShader(tf3d::data::ApplicationState &appState,
                                                                     const std::string &source)
        {
            static std::mutex mutex;
            static std::unordered_map<std::string, std::weak_ptr<tf3d::base::ComputeShader>> shaders;

            const std::scoped_lock lock(mutex);
            if (auto shader = shaders[source].lock())
                return shader;

            auto compiled = appState.resourceManager->GetComputeShader("MaskRasterizer", source);
            if (!compiled.has_value())
                return nullptr;
            auto shader     = std::make_shared<tf3d::base::ComputeShader>(std::move(*compiled));
            shaders[source] = shader;
            return shader;
        }
    } // namespace

    MaskRasterizer::MaskRasterizer(tf3d::data::ApplicationState *appState,
                                   bool allowNegativeValues)
        : m_AppState(appState),
          m_AllowNegativeValues(allowNegativeValues)
    {
        if (m_AppState == nullptr)
            return;

        m_StrokeSettingsBuffer = std::make_shared<ShaderStorageBuffer>();
        m_StrokeRangesBuffer   = std::make_shared<ShaderStorageBuffer>();
        m_StrokePointsBuffer   = std::make_shared<ShaderStorageBuffer>();
        m_StrokeBoxesBuffer    = std::make_shared<ShaderStorageBuffer>();
        m_CopyShader           = m_AppState->resourceManager->LoadComputeShader("generation/utils/mask_copy");
        if (m_AllowNegativeValues) {
            m_SignedPreviewShader = m_AppState->resourceManager->LoadComputeShader("generation/utils/mask_visualize");
        }
    }

    tf3d::base::ComputeShader *MaskRasterizer::GetShader(const BaseMaskGenerator &baseGenerator, int runtimeMode)
    {
        const auto [entry, isNew] = m_Shaders.try_emplace(runtimeMode);
        if (isNew && m_AppState != nullptr) {
            std::string source = baseGenerator.BuildShaderSource(runtimeMode, m_AllowNegativeValues ? "r16f" : "r16");
            if (!source.empty()) {
                utils::ReplaceAll(source, "TF3D_STROKE_BOX_SEGMENTS", std::to_string(kStrokeBoxSegments));
                entry->second = AcquireMaskShader(*m_AppState, source);
            }
            if (entry->second == nullptr)
                TF3D_LOG_ERROR("Mask shader for mode {} is unavailable; the mask cannot be rendered.", runtimeMode);
        }
        return entry->second.get();
    }

    int MaskRasterizer::UploadStrokes(const std::vector<MaskStroke> &strokes, const MaskStroke *activeStroke)
    {
        std::vector<glm::vec4> settings;
        std::vector<glm::ivec4> ranges;
        std::vector<glm::vec4> points;
        std::vector<glm::vec4> boxes;

        const auto appendBox = [&](const MaskStroke &stroke, size_t first, size_t last) {
            glm::vec2 lowest(stroke.points[first].x, stroke.points[first].y);
            glm::vec2 highest = lowest;
            for (size_t index = first + 1; index <= last; ++index) {
                const glm::vec2 point(stroke.points[index].x, stroke.points[index].y);
                lowest  = glm::min(lowest, point);
                highest = glm::max(highest, point);
            }
            boxes.emplace_back(lowest, highest);
        };

        const auto appendStroke = [&](const MaskStroke &stroke) {
            if (stroke.points.empty()) {
                return;
            }
            settings.emplace_back(stroke.strength,
                                  stroke.size,
                                  stroke.falloff,
                                  static_cast<float>(static_cast<int>(stroke.mode)));

            const size_t firstBox  = boxes.size();
            const size_t lastPoint = stroke.points.size() - 1;
            appendBox(stroke, 0, lastPoint);
            for (size_t first = 0; first < lastPoint; first += kStrokeBoxSegments) {
                appendBox(stroke, first, std::min(first + kStrokeBoxSegments, lastPoint));
            }

            ranges.emplace_back(static_cast<int>(points.size()),
                                static_cast<int>(stroke.points.size()),
                                static_cast<int>(firstBox),
                                static_cast<int>(boxes.size() - firstBox));
            for (const auto &point : stroke.points) {
                points.emplace_back(point.x, point.y, 0.0f, 0.0f);
            }
        };

        for (const auto &stroke : strokes) {
            appendStroke(stroke);
        }

        if (activeStroke != nullptr) {
            appendStroke(*activeStroke);
        }

        const int strokeCount = static_cast<int>(settings.size());
        const auto upload     = [](ShaderStorageBuffer &buffer, auto &values) {
            if (values.empty())
                values.emplace_back(0);
            buffer.SetData(values.data(), static_cast<unsigned int>(values.size() * sizeof(values[0])));
        };
        upload(*m_StrokeSettingsBuffer, settings);
        upload(*m_StrokeRangesBuffer, ranges);
        upload(*m_StrokePointsBuffer, points);
        upload(*m_StrokeBoxesBuffer, boxes);
        return strokeCount;
    }

    bool MaskRasterizer::Render(GeneratorData *sourceData,
                                const GenerationContext *context,
                                const BaseMaskGenerator &baseGenerator,
                                const BaseMaskGenerator::State &baseState,
                                const std::vector<MaskStroke> &strokes,
                                const MaskStroke *activeStroke,
                                GeneratorTexture *destination)
    {
        if (destination == nullptr || context == nullptr || destination->GetWidth() <= 0) {
            return false;
        }

        const bool hasBase = baseState.runtimeMode >= 0;
        if (hasBase && (sourceData == nullptr || !baseGenerator.IsAvailable())) {
            return false;
        }

        auto *shader = GetShader(baseGenerator, baseState.runtimeMode);
        if (shader == nullptr) {
            return false;
        }

        const int strokeCount = UploadStrokes(strokes, activeStroke);
        if (hasBase) {
            if (baseGenerator.UsesTerrainMips(baseState.runtimeMode)) {
                sourceData->GenerateMipmaps();
            }
            sourceData->BindAsTexture(0);
        }

        {
            TF3D_PROFILE_GPU_SCOPE("generation/mask/gpu");
            destination->BindForCompute(1);
            m_StrokeSettingsBuffer->Bind(2);
            m_StrokeRangesBuffer->Bind(3);
            m_StrokePointsBuffer->Bind(4);
            m_StrokeBoxesBuffer->Bind(5);

            shader->Bind();
            baseGenerator.ApplyToShader(baseState, *shader);
            shader->SetUniform1i("u_Resolution", destination->GetWidth());
            shader->SetUniform1i("u_AllowNegativeValues", m_AllowNegativeValues ? 1 : 0);
            shader->SetUniform1i("u_StrokeCount", strokeCount);
            shader->SetUniform1f("u_TileSize", context->tileSize);

            const auto workgroupSize = std::max(context->gpuWorkgroupSize, 1);
            const auto dispatchSize  = (destination->GetWidth() + workgroupSize - 1) / workgroupSize;
            shader->Dispatch(dispatchSize, dispatchSize, 1);
            shader->SetMemoryBarrier();
        }

        destination->GenerateMipmaps();
        return true;
    }

    GeneratorTexture *MaskRasterizer::GetPreviewTexture(GeneratorTexture *sourceTexture,
                                                        GeneratorTexture *visualizationTexture,
                                                        bool invert)
    {
        if (sourceTexture == nullptr || visualizationTexture == nullptr || m_AppState == nullptr) {
            return sourceTexture;
        }

        const int visualizationResolution = visualizationTexture->GetWidth();
        if (visualizationResolution <= 0) {
            return sourceTexture;
        }

        tf3d::base::ComputeShader *previewShader = nullptr;
        if (m_AllowNegativeValues) {
            if (!m_SignedPreviewShader.has_value()) {
                return sourceTexture;
            }
            previewShader = &*m_SignedPreviewShader;
        } else {
            if (!invert || !m_CopyShader.has_value()) {
                return sourceTexture;
            }
            previewShader = &*m_CopyShader;
        }

        sourceTexture->Bind(0);
        visualizationTexture->BindForCompute(1);
        previewShader->Bind();
        previewShader->SetUniform1i("u_Resolution", visualizationResolution);
        previewShader->SetUniform1i("u_SourceMask", 0);
        previewShader->SetUniform1i("u_Invert", invert ? 1 : 0);
        const auto workgroupSize = m_AppState->constants.gpuWorkgroupSize;
        const auto dispatchSize  = (visualizationResolution + workgroupSize - 1) / workgroupSize;
        previewShader->Dispatch(dispatchSize, dispatchSize, 1);
        previewShader->SetMemoryBarrier();
        return visualizationTexture;
    }

} // namespace tf3d::generators
