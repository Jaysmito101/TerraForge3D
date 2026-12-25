#pragma once

#include "API/Api.h"

#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <vector>

namespace tf3d::api::viewports
{

    using PositiveInteger = Range<1, std::numeric_limits<int32_t>::max()>;

    enum class ViewportMode {
        Object,
        Wireframe,
        Heightmap,
        TextureSlot
    };

    struct DisplaySize {
        double Width;
        double Height;
    };

    struct ViewportInfo {
        int32_t ViewportId;
        bool Visible;
        bool Active;
        DisplaySize Display;
        std::optional<std::string> Mode;
    };

    struct ViewportList {
        std::vector<ViewportInfo> Viewports;
    };

    struct Vector2 {
        double X;
        double Y;
    };

    struct Vector3 {
        double X;
        double Y;
        double Z;
    };

    struct CameraChanges {
        std::optional<Vector3> Target;
        std::optional<Positive> Distance;
        std::optional<double> Azimuth;
        std::optional<double> Elevation;
        std::optional<Positive> FieldOfView;
    };

    struct HeightmapChanges {
        std::optional<Vector2> Offset;
        std::optional<Positive> Scale;
    };

    struct ChannelInput {
        Range<0, 5> TextureSlot;
        Range<0, 3> Channel;
    };

    struct TextureSlotChanges {
        std::optional<bool> DetailedMode;
        std::optional<Range<0, 5>> TextureSlot;
        std::optional<List<ChannelInput, 4, 4>> Channels;
        std::optional<Vector2> Offset;
        std::optional<Positive> Scale;
    };

    struct ViewportChanges {
        std::optional<ViewportMode> Mode;
        std::optional<CameraChanges> Camera;
        std::optional<HeightmapChanges> Heightmap;
        std::optional<TextureSlotChanges> TextureSlot;
    };

    struct GetInput {
        FIELD(ViewportId, "Viewport to read. Find IDs with viewports.list.", PositiveInteger);
    };

    struct UpdateInput {
        FIELD(ViewportId, "Viewport to update. Find IDs with viewports.list.", PositiveInteger);
        FIELD(State, "Settings to change. Omitted fields keep their value.", ViewportChanges);
    };

    struct CaptureInput {
        FIELD(ViewportId, "Viewport to capture. Find IDs with viewports.list.", PositiveInteger);
        FIELD(MaxDimension, "Longest side of the image. Larger viewports are scaled down.", std::optional<PositiveInteger>);
    };

    Result<ViewportList> ListViewports(const App &app, const NoInput &);
    Result<Json> GetViewport(const App &app, const GetInput &in);
    Result<Json> UpdateViewport(const App &app, const UpdateInput &in);
    Result<JpegImage> CaptureViewport(const App &app, const CaptureInput &in);

    std::vector<Endpoint> GetEndpoints();

} // namespace tf3d::api::viewports
