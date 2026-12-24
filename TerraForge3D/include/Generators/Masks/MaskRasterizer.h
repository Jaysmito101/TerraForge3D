#pragma once

#include "Base/Base.h"
#include "Generators/GeneratorData.h"
#include "Generators/GenerationContext.h"
#include "Generators/GeneratorTexture.h"
#include "Generators/Masks/BaseMaskGenerator.h"
#include "Generators/Masks/MaskTool.h"

#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

TF3D_FWD_DEC_CLASS(ComputeShader, tf3d::base)
TF3D_FWD_DEC_CLASS(ShaderStorageBuffer, tf3d::base)
TF3D_FWD_DEC_CLASS(ApplicationState, tf3d::data)

namespace tf3d::generators
{

    class MaskRasterizer
    {
    public:
        static constexpr int kStrokeBoxSegments = 16;

        MaskRasterizer(tf3d::data::ApplicationState *appState,
                       bool allowNegativeValues = false);
        ~MaskRasterizer() = default;

        MaskRasterizer(const MaskRasterizer &)                = delete;
        MaskRasterizer &operator=(const MaskRasterizer &)     = delete;
        MaskRasterizer(MaskRasterizer &&) noexcept            = default;
        MaskRasterizer &operator=(MaskRasterizer &&) noexcept = default;

        bool Render(GeneratorData *sourceData,
                    const GenerationContext *context,
                    const BaseMaskGenerator &baseGenerator,
                    const BaseMaskGenerator::State &baseState,
                    const std::vector<MaskStroke> &strokes,
                    const MaskStroke *activeStroke,
                    GeneratorTexture *destination);

        GeneratorTexture *GetPreviewTexture(GeneratorTexture *sourceTexture,
                                            GeneratorTexture *visualizationTexture,
                                            bool invert);

    private:
        tf3d::base::ComputeShader *GetShader(const BaseMaskGenerator &baseGenerator, int runtimeMode);
        int UploadStrokes(const std::vector<MaskStroke> &strokes, const MaskStroke *activeStroke);

        tf3d::data::ApplicationState *m_AppState = nullptr;
        bool m_AllowNegativeValues               = false;
        std::unordered_map<int, std::shared_ptr<tf3d::base::ComputeShader>> m_Shaders; 
        std::optional<tf3d::base::ComputeShader> m_CopyShader;
        std::optional<tf3d::base::ComputeShader> m_SignedPreviewShader;
        std::shared_ptr<tf3d::base::ShaderStorageBuffer> m_StrokeSettingsBuffer;
        std::shared_ptr<tf3d::base::ShaderStorageBuffer> m_StrokeRangesBuffer;
        std::shared_ptr<tf3d::base::ShaderStorageBuffer> m_StrokePointsBuffer;
        std::shared_ptr<tf3d::base::ShaderStorageBuffer> m_StrokeBoxesBuffer;
    };

} // namespace tf3d::generators
