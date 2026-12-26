#pragma once

#include "API/Api.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace tf3d::api::biomes::masks
{

    struct Get;
    struct GetSchema;
    struct Update;

    namespace strokes
    {
        struct Begin;
        struct Append;
        struct Finish;
        struct Undo;
        struct Clear;
    } // namespace strokes

    inline constexpr int32_t MaxStrokes         = 128;
    inline constexpr int32_t MaxPointsPerStroke = 4096;
    inline constexpr int32_t MaxPointsPerAppend = 1024;
    inline constexpr int32_t MaxPoints          = 65536;
    inline constexpr double MinBrushSize        = 0.005;
    inline constexpr double MaxBrushSize        = 2.0;

    using MaskKind   = rfl::Literal<"biome", "base-noise", "custom-base-shape", "filter", "filter-guide">;
    using StrokeMode = rfl::Literal<"paint", "erase", "paint-negative">;

    struct Preview {
        bool visible;
        bool inverted;
    };

    struct StrokeInfo {
        int32_t index;
        int32_t pointCount;
    };

    struct ActiveStroke {
        int32_t pointCount;
    };

    struct CoordinateSpace {
        std::string type              = "normalized-terrain-uv";
        double minimum                = 0.0;
        double maximum                = 1.0;
        std::string uAxis             = "0 at minimum world X; 1 at maximum world X";
        std::string vAxis             = "0 at maximum world Z; 1 at minimum world Z";
        std::string resolutionMapping = "Texel centers are (x + 0.5) / resolution, (y + 0.5) / resolution.";
    };

    struct Limit {
        double minimum;
        double maximum;
    };

    struct Limits {
        int32_t maxCompletedStrokes = MaxStrokes;
        int32_t maxPointsPerStroke  = MaxPointsPerStroke;
        int32_t maxPointsPerAppend  = MaxPointsPerAppend;
        int32_t maxTotalPoints      = MaxPoints;
        Limit brushSize             = {MinBrushSize, MaxBrushSize};
        Limit strength              = {0.0, 1.0};
        Limit falloff               = {0.0, 1.0};
    };

    struct MaskLinks {
        OperationLink update;
        OperationLink beginStroke;
        OperationLink appendStroke;
        OperationLink finishStroke;
        OperationLink undoStroke;
        OperationLink clearStrokes;
    };

    struct MaskState {
        OperationLink reference;
        MaskKind kind;
        std::string revision;
        std::string processedRevision;
        bool dirty;
        int32_t resolution;
        Json baseMask;
        OperationLink baseMaskSchema;
        Preview preview;
        std::vector<StrokeInfo> strokes;
        std::optional<ActiveStroke> activeStroke;
        int32_t strokeCount;
        int32_t pointCount;
        std::vector<StrokeMode> allowedModes;
        CoordinateSpace coordinateSpace;
        Limits limits;
        MaskLinks operations;
    };

    struct MaskSchema {
        MaskKind kind;
        Json baseMask;
    };

    struct MaskTarget {
        FIELD(BiomeId, "Biome that owns the mask.", Text);
        FIELD(MaskKind, "Which kind of mask to use. A filter mask limits where the result shows; a filter-guide "
                        "mask steers the filter while it runs, and only some filters have one.",
              masks::MaskKind);
        FIELD(FilterId, "Filter that owns the mask. Only for the filter and filter-guide kinds.", std::optional<Text>);
        FIELD(MaskIndex, "Layer to use, starting at 0. Only for the custom-base-shape kind.", std::optional<Range<0, 31>>);
    };

    struct PreviewChanges {
        std::optional<bool> Visible;
        std::optional<bool> Inverted;
    };

    struct MaskChanges {
        std::optional<Json> BaseMask;
        std::optional<PreviewChanges> Preview;
    };

    struct UpdateInput {
        rfl::Flatten<MaskTarget> target;
        FIELD(State, "Settings to change. Omitted fields keep their value.", MaskChanges);
    };

    struct Point {
        Range<0.0, 1.0> U;
        Range<0.0, 1.0> V;
    };

    struct BeginInput {
        rfl::Flatten<MaskTarget> target;
        FIELD(Point, "Where the stroke starts, in terrain UV.", masks::Point);
        FIELD(Size, "Brush size.", Range<MinBrushSize, MaxBrushSize>);
        FIELD(Strength, "How strongly the brush paints.", Range<0.0, 1.0>);
        FIELD(Falloff, "How softly the brush fades at its edge.", Range<0.0, 1.0>);
        FIELD(Mode, "paint-negative only works on masks that allow negative values.", StrokeMode);
    };

    struct AppendInput {
        rfl::Flatten<MaskTarget> target;
        FIELD(Points, "Points to add, in terrain UV.", List<Point, 1, MaxPointsPerAppend>);
    };

    Json UpdateSchema(const App &app);

    Result<MaskState> GetMask(const App &app, const MaskTarget &in);
    Result<MaskSchema> GetMaskSchema(const App &app, const MaskTarget &in);
    Result<MaskState> UpdateMask(const App &app, const UpdateInput &in);

    Result<MaskState> BeginStroke(const App &app, const BeginInput &in);
    Result<MaskState> AppendStroke(const App &app, const AppendInput &in);
    Result<MaskState> FinishStroke(const App &app, const MaskTarget &in);
    Result<MaskState> UndoStroke(const App &app, const MaskTarget &in);
    Result<MaskState> ClearStrokes(const App &app, const MaskTarget &in);

    std::vector<Endpoint> GetEndpoints();

} // namespace tf3d::api::biomes::masks
