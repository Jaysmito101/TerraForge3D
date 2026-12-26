#include "API/Endpoints/Masks.h"
#include "API/Endpoints/Biomes.h"
#include "API/Endpoints/Filters.h"
#include "Generators/BaseNoiseGenerator.h"
#include "Generators/BiomeCustomBaseShape.h"
#include "Generators/BiomeManager.h"
#include "Generators/Filters/BiomeFilter.h"
#include "Generators/GenerationManager.h"
#include "Generators/Masks/MaskLayer.h"

#include <functional>

namespace tf3d::api::biomes::masks
{

    ENDPOINT(Get, {
        ABOUT("Read one mask layer, its revision and resolution, base-mask settings, preview "
              "options, stroke counts, limits, coordinate contract, and operation references. "
              "Filter targets require FilterId; custom-base-shape targets require MaskIndex.",
              .readOnly = true);
        INPUT(MaskTarget);
        OUTPUT(MaskState);
        HANDLER(GetMask);
    });

    ENDPOINT(GetSchema, {
        ABOUT("Return the base-mask settings schema for this exact mask layer. Use MaskKind and, "
              "for filter or custom-base-shape layers, FilterId or MaskIndex to select the mask.",
              .readOnly = true);
        INPUT(MaskTarget);
        OUTPUT(MaskSchema);
        HANDLER(GetMaskSchema);
    });

    ENDPOINT(Update, {
        ABOUT("Partially update the base-mask settings or display-only preview options. Preview "
              "visibility and inversion do not change generated terrain revisions.");
        INPUT(UpdateInput, UpdateSchema);
        OUTPUT(MaskState);
        HANDLER(UpdateMask);
    });

    namespace strokes
    {

        ENDPOINT(Begin, {
            ABOUT("Start one interactive stroke with its initial normalized terrain UV point and "
                  "brush settings. A mask can have only one active stroke.");
            INPUT(BeginInput);
            OUTPUT(MaskState);
            HANDLER(BeginStroke);
        });

        ENDPOINT(Append, {
            ABOUT("Append between 1 and 1024 normalized terrain UV points to the active stroke. "
                  "Points are validated as a batch before any are applied.");
            INPUT(AppendInput);
            OUTPUT(MaskState);
            HANDLER(AppendStroke);
        });

        ENDPOINT(Finish, {
            ABOUT("Finish the current stroke and add it to the bounded undo history.");
            INPUT(MaskTarget);
            OUTPUT(MaskState);
            HANDLER(FinishStroke);
        });

        ENDPOINT(Undo, {
            ABOUT("Discard the active stroke, or remove the most recently completed stroke when no "
                  "stroke is active.");
            INPUT(MaskTarget);
            OUTPUT(MaskState);
            HANDLER(UndoStroke);
        });

        ENDPOINT(Clear, {
            ABOUT("Remove all completed and active strokes from the selected mask. Base-mask "
                  "settings are preserved.",
                  .destructive = true);
            INPUT(MaskTarget);
            OUTPUT(MaskState);
            HANDLER(ClearStrokes);
        });

    } // namespace strokes

    std::vector<Endpoint> GetEndpoints()
    {
        return Endpoints<Get,
                         GetSchema,
                         Update,
                         strokes::Begin,
                         strokes::Append,
                         strokes::Finish,
                         strokes::Undo,
                         strokes::Clear>();
    }

    using generators::BiomeManager;
    using generators::MaskLayer;
    using generators::MaskStroke;
    using generators::MaskStrokeMode;

    struct Mask {
        BiomeManager &biome;
        MaskLayer &layer;
        std::function<bool()> publish;
    };

    Json UpdateSchema(const App &app)
    {
        Json schema                     = InputSchemaOf<UpdateInput>();
        Json &state                     = schema["properties"]["State"];
        state["properties"]["BaseMask"] = app.generation.GetBiomes().front()->GetBaseMaskSchema();
        return schema;
    }

    static std::optional<ApiFailure> CheckTarget(const MaskTarget &target)
    {
        const std::string kind  = target.MaskKind->name();
        const bool usesFilter   = kind == "filter" || kind == "filter-guide";
        const bool usesIndex    = kind == "custom-base-shape";
        const bool hasFilterId  = target.FilterId.value().has_value();
        const bool hasMaskIndex = target.MaskIndex.value().has_value();
        if (usesFilter == hasFilterId && usesIndex == hasMaskIndex) {
            return std::nullopt;
        }
        if (usesFilter) {
            return Rejected("Filter masks require FilterId and do not accept MaskIndex.");
        }
        if (usesIndex) {
            return Rejected("Custom base-shape masks require MaskIndex and do not accept FilterId.");
        }
        return Rejected("FilterId and MaskIndex do not apply to this MaskKind.");
    }

    static Result<Mask> FindMask(const App &app, const MaskTarget &target)
    {
        BiomeManager *biome = app.generation.FindBiome(target.BiomeId->value());
        if (biome == nullptr) {
            return BiomeNotFound(target.BiomeId->value());
        }
        if (auto failure = CheckTarget(target)) {
            return *failure;
        }

        MaskLayer *layer = nullptr;
        std::function<bool()> publish;
        switch (target.MaskKind->value()) {
            case MaskKind::value_of<"biome">():
                layer   = biome->GetMaskLayer();
                publish = [] { return true; };
                break;
            case MaskKind::value_of<"base-noise">(): {
                auto *noise = biome->GetBaseNoiseGenerator();
                layer       = noise->GetMaskLayer();
                publish     = [noise] {
                    noise->PublishMaskState();
                    return true;
                };
                break;
            }
            case MaskKind::value_of<"custom-base-shape">(): {
                auto *shape = biome->GetCustomBaseShape();
                layer       = shape->GetMaskLayer(static_cast<std::size_t>(target.MaskIndex.value()->value()));
                publish     = [shape] {
                    shape->PublishMaskState();
                    return true;
                };
                break;
            }
            case MaskKind::value_of<"filter">():
            case MaskKind::value_of<"filter-guide">(): {
                const std::string &filterId = target.FilterId.value()->value();
                const auto filter           = biome->FindFilter(filterId);
                if (filter == nullptr) {
                    return filters::FilterNotFound(filterId);
                }
                layer   = target.MaskKind->name() == "filter-guide" ? filter->GetGuideLayer() : filter->GetMaskLayer();
                publish = [biome, filterId] { return biome->PublishFilterMaskState(filterId); };
                break;
            }
        }
        if (layer == nullptr) {
            return Rejected("The selected mask does not exist.");
        }
        return Mask{*biome, *layer, std::move(publish)};
    }

    static int32_t CountPoints(const generators::MaskTool::State &tool)
    {
        std::size_t count = tool.activeStroke ? tool.activeStroke->points.size() : 0;
        for (const auto &stroke : tool.strokes) {
            count += stroke.points.size();
        }
        return static_cast<int32_t>(count);
    }

    static MaskState Describe(const MaskTarget &target, const Mask &mask)
    {
        const MaskLayer &layer = mask.layer;
        const auto snapshot    = layer.GetState();
        const auto &tool       = snapshot.value.tool;
        const Json parameters  = ToJson(target);

        std::vector<StrokeInfo> strokes;
        for (const auto &stroke : tool.strokes) {
            strokes.push_back({static_cast<int32_t>(strokes.size()), static_cast<int32_t>(stroke.points.size())});
        }

        std::optional<ActiveStroke> activeStroke;
        if (tool.activeStroke) {
            activeStroke = ActiveStroke{static_cast<int32_t>(tool.activeStroke->points.size())};
        }

        std::vector<StrokeMode> allowedModes = {StrokeMode::make<"paint">(), StrokeMode::make<"erase">()};
        if (layer.AllowsNegativeValues()) {
            allowedModes.push_back(StrokeMode::make<"paint-negative">());
        }

        return {.reference         = LinkTo<Get>(parameters),
                .kind              = target.MaskKind.value(),
                .revision          = std::to_string(layer.GetStateRevision()),
                .processedRevision = std::to_string(layer.GetProcessedRevision()),
                .dirty             = layer.RequireUpdation(),
                .resolution        = layer.GetResolution(),
                .baseMask          = layer.SaveBaseMaskSettings()->ToJson(),
                .baseMaskSchema    = LinkTo<GetSchema>(parameters),
                .preview           = {layer.GetPreviewVisible(), layer.GetInvertPreview()},
                .strokes           = std::move(strokes),
                .activeStroke      = activeStroke,
                .strokeCount       = static_cast<int32_t>(tool.strokes.size()),
                .pointCount        = CountPoints(tool),
                .allowedModes      = std::move(allowedModes),
                .coordinateSpace   = {},
                .limits            = {},
                .operations        = {LinkTo<Update>(parameters),
                                      LinkTo<strokes::Begin>(parameters),
                                      LinkTo<strokes::Append>(parameters),
                                      LinkTo<strokes::Finish>(parameters),
                                      LinkTo<strokes::Undo>(parameters),
                                      LinkTo<strokes::Clear>(parameters)}};
    }

    static std::optional<ApiFailure> Publish(const Mask &mask)
    {
        if (!mask.publish()) {
            return Broken("The owning generation node could not publish the updated mask.");
        }
        mask.biome.MarkMaskUpdated();
        return std::nullopt;
    }

    static Result<MaskState> PublishAndDescribe(const MaskTarget &target, const Mask &mask)
    {
        if (auto failure = Publish(mask)) {
            return *failure;
        }
        return Describe(target, mask);
    }

    Result<MaskState> GetMask(const App &app, const MaskTarget &in)
    {
        const auto found = FindMask(app, in);
        if (const auto *failure = std::get_if<ApiFailure>(&found)) {
            return *failure;
        }
        return Describe(in, std::get<Mask>(found));
    }

    Result<MaskSchema> GetMaskSchema(const App &app, const MaskTarget &in)
    {
        const auto found = FindMask(app, in);
        if (const auto *failure = std::get_if<ApiFailure>(&found)) {
            return *failure;
        }
        return MaskSchema{in.MaskKind.value(), std::get<Mask>(found).layer.GetBaseMaskSchema()};
    }

    Result<MaskState> UpdateMask(const App &app, const UpdateInput &in)
    {
        const MaskTarget &target = in.target.value();
        const auto found         = FindMask(app, target);
        if (const auto *failure = std::get_if<ApiFailure>(&found)) {
            return *failure;
        }
        const Mask &mask    = std::get<Mask>(found);
        const auto &base    = in.State->BaseMask;
        const auto &preview = in.State->Preview;
        if (!base && !preview) {
            return Rejected("State must update BaseMask or Preview.");
        }
        if (base && base->empty()) {
            return Rejected("BaseMask must contain at least one setting.");
        }
        if (preview && !preview->Visible && !preview->Inverted) {
            return Rejected("Preview must update Visible or Inverted.");
        }

        if (base) {
            auto failure = CheckSettings(
                *base, mask.layer.GetBaseMaskSchema(), "BaseMask does not match this mask layer's schema.");
            if (failure) {
                return *failure;
            }
            std::string error;
            if (!mask.layer.UpdateBaseMaskSettings(exporters::CreateSerializerNodeFromJson(*base), error)) {
                return Rejected(error);
            }
            if ((failure = Publish(mask))) {
                return *failure;
            }
        }
        if (preview) {
            mask.layer.SetPreviewSettings(preview->Visible.value_or(mask.layer.GetPreviewVisible()),
                                          preview->Inverted.value_or(mask.layer.GetInvertPreview()));
        }
        return Describe(target, mask);
    }

    static glm::vec2 ToVector(const Point &point)
    {
        return {static_cast<float>(point.U.value()), static_cast<float>(point.V.value())};
    }

    static MaskStrokeMode ToStrokeMode(const StrokeMode &mode)
    {
        switch (mode.value()) {
            case StrokeMode::value_of<"erase">():
                return MaskStrokeMode::Erase;
            case StrokeMode::value_of<"paint-negative">():
                return MaskStrokeMode::PaintNegative;
            default:
                return MaskStrokeMode::Paint;
        }
    }

    Result<MaskState> BeginStroke(const App &app, const BeginInput &in)
    {
        const MaskTarget &target = in.target.value();
        const auto found         = FindMask(app, target);
        if (const auto *failure = std::get_if<ApiFailure>(&found)) {
            return *failure;
        }
        const Mask &mask    = std::get<Mask>(found);
        const auto snapshot = mask.layer.GetState();
        const auto &tool    = snapshot.value.tool;
        if (tool.activeStroke) {
            return Rejected("A stroke is already active for this mask.");
        }
        if (tool.strokes.size() >= MaxStrokes || CountPoints(tool) >= MaxPoints) {
            return Rejected("The mask has reached its retained stroke or point limit; clear or undo strokes first.");
        }

        const MaskStrokeMode mode = ToStrokeMode(in.Mode.value());
        if (mode == MaskStrokeMode::PaintNegative && !mask.layer.AllowsNegativeValues()) {
            return Rejected("Mode must be paint or erase for this mask layer.");
        }

        MaskStroke stroke;
        stroke.points   = {ToVector(in.Point.value())};
        stroke.size     = static_cast<float>(in.Size->value());
        stroke.strength = static_cast<float>(in.Strength->value());
        stroke.falloff  = static_cast<float>(in.Falloff->value());
        stroke.mode     = mode;
        if (!mask.layer.BeginStroke(std::move(stroke))) {
            return Broken("The mask could not begin the stroke.");
        }
        return PublishAndDescribe(target, mask);
    }

    Result<MaskState> AppendStroke(const App &app, const AppendInput &in)
    {
        const MaskTarget &target = in.target.value();
        const auto found         = FindMask(app, target);
        if (const auto *failure = std::get_if<ApiFailure>(&found)) {
            return *failure;
        }
        const Mask &mask    = std::get<Mask>(found);
        const auto snapshot = mask.layer.GetState();
        const auto &tool    = snapshot.value.tool;
        if (!tool.activeStroke) {
            return Rejected("Begin a stroke before appending points.");
        }

        std::vector<glm::vec2> points;
        for (const Point &point : in.Points->value()) {
            points.push_back(ToVector(point));
        }
        if (tool.activeStroke->points.size() + points.size() > MaxPointsPerStroke ||
            CountPoints(tool) + points.size() > MaxPoints) {
            return Rejected("Appending these points would exceed the stroke or total point limit.");
        }
        if (!mask.layer.AppendStrokePoints(points)) {
            return Broken("The mask could not append stroke points.");
        }
        return PublishAndDescribe(target, mask);
    }

    Result<MaskState> FinishStroke(const App &app, const MaskTarget &in)
    {
        const auto found = FindMask(app, in);
        if (const auto *failure = std::get_if<ApiFailure>(&found)) {
            return *failure;
        }
        const Mask &mask    = std::get<Mask>(found);
        const auto snapshot = mask.layer.GetState();
        const auto &tool    = snapshot.value.tool;
        if (!tool.activeStroke) {
            return Rejected("There is no active stroke to finish.");
        }
        if (tool.activeStroke->points.empty() || tool.activeStroke->points.size() > MaxPointsPerStroke ||
            CountPoints(tool) > MaxPoints || tool.strokes.size() >= MaxStrokes) {
            return Rejected("The active stroke cannot be finished because a retention limit is exceeded.");
        }
        if (!mask.layer.FinishStroke()) {
            return Broken("The active mask stroke could not be finished.");
        }
        return PublishAndDescribe(in, mask);
    }

    Result<MaskState> UndoStroke(const App &app, const MaskTarget &in)
    {
        const auto found = FindMask(app, in);
        if (const auto *failure = std::get_if<ApiFailure>(&found)) {
            return *failure;
        }
        const Mask &mask = std::get<Mask>(found);
        return mask.layer.UndoStroke() ? PublishAndDescribe(in, mask) : Describe(in, mask);
    }

    Result<MaskState> ClearStrokes(const App &app, const MaskTarget &in)
    {
        const auto found = FindMask(app, in);
        if (const auto *failure = std::get_if<ApiFailure>(&found)) {
            return *failure;
        }
        const Mask &mask = std::get<Mask>(found);
        return mask.layer.ClearStrokes() ? PublishAndDescribe(in, mask) : Describe(in, mask);
    }

} // namespace tf3d::api::biomes::masks
