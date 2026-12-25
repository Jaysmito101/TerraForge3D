#include "API/Endpoints/Viewports.h"
#include "Base/FrameBuffer.h"
#include "Misc/ViewportManager.h"
#include "Renderer/RendererViewport.h"

#include <avir/avir.h>
#include <stb/stb_image_write.h>

#include <algorithm>
#include <cmath>

namespace tf3d::api::viewports
{

    ENDPOINT(List, {
        ABOUT("List all currently visible TerraForge3D viewports. Use the returned ViewportId with "
              "the get, update, and capture operations.",
              .readOnly = true);
        OUTPUT(ViewportList);
        HANDLER(ListViewports);
    });

    ENDPOINT(Get, {
        ABOUT("Return the selected viewport's complete structured state. The state includes viewport "
              "layout and lifecycle flags, current mode, camera settings, heightmap controls, "
              "texture-slot controls, and interaction state.",
              .readOnly = true);
        INPUT(GetInput);
        OUTPUT(Json);
        HANDLER(GetViewport);
    });

    ENDPOINT(Update, {
        ABOUT("Update selected viewport state using a partial hierarchical object. You can change "
              "viewport mode, camera settings, heightmap pan/zoom, or texture-slot settings. "
              "Viewport layout, camera projection and clipping, render size, mouse position, and "
              "terrain hit position are returned by viewports.get but are not accepted here.");
        INPUT(UpdateInput);
        OUTPUT(Json);
        HANDLER(UpdateViewport);
    });

    ENDPOINT(Capture, {
        ABOUT("Return the requested viewport as a JPEG image. Optionally pass MaxDimension to "
              "downscale the image before encoding, which reduces image size and token usage; the "
              "aspect ratio is preserved and the image is never upscaled.",
              .readOnly = true);
        INPUT(CaptureInput);
        OUTPUT(JpegImage);
        HANDLER(CaptureViewport);
    });

    std::vector<Endpoint> GetEndpoints()
    {
        return Endpoints<List, Get, Update, Capture>();
    }

    using misc::ViewportManager;
    using renderer::RendererViewportMode;

    static_assert(static_cast<int>(RendererViewportMode::Count) == 4,
                  "Add the new mode to ViewportMode in Viewports.h.");

    constexpr int JpegQuality = 90;

    static ViewportManager *FindViewport(const App &app, int32_t id)
    {
        for (ViewportManager *viewport : app.viewports) {
            if (viewport != nullptr && viewport->GetRendererViewport() != nullptr &&
                static_cast<int32_t>(viewport->GetID()) == id) {
                return viewport;
            }
        }
        return nullptr;
    }

    static ApiFailure ViewportNotFound(int32_t id)
    {
        return NotFound(errors::ViewportNotFound, "Viewport", std::to_string(id));
    }

    Result<ViewportList> ListViewports(const App &app, const NoInput &)
    {
        ViewportList list;
        for (ViewportManager *viewport : app.viewports) {
            if (viewport == nullptr || !viewport->IsVisible()) {
                continue;
            }
            std::optional<std::string> mode;
            if (const auto *renderer = viewport->GetRendererViewport()) {
                mode = renderer::RendererViewportModeToString(renderer->GetMode());
            }
            list.Viewports.push_back({static_cast<int32_t>(viewport->GetID()),
                                      true,
                                      viewport->IsActive(),
                                      {viewport->GetDisplayWidth(), viewport->GetDisplayHeight()},
                                      mode});
        }
        return list;
    }

    Result<Json> GetViewport(const App &app, const GetInput &in)
    {
        const ViewportManager *viewport = FindViewport(app, in.ViewportId->value());
        if (viewport == nullptr) {
            return ViewportNotFound(in.ViewportId->value());
        }
        return viewport->Save()->ToJson();
    }

    Result<Json> UpdateViewport(const App &app, const UpdateInput &in)
    {
        ViewportManager *viewport = FindViewport(app, in.ViewportId->value());
        if (viewport == nullptr) {
            return ViewportNotFound(in.ViewportId->value());
        }
        return ApplySettings(
            ToJson(in.State.value()),
            [viewport] { return viewport->Save(); },
            [viewport](const auto &state) {
                viewport->Load(state);
                return true;
            });
    }

    static void ScaleDown(std::vector<std::uint8_t> &pixels, int &width, int &height, int maxDimension)
    {
        const double scale = static_cast<double>(maxDimension) / std::max(width, height);
        if (scale >= 1.0) {
            return;
        }
        const int scaledWidth  = std::max(1, static_cast<int>(std::lround(width * scale)));
        const int scaledHeight = std::max(1, static_cast<int>(std::lround(height * scale)));
        std::vector<std::uint8_t> scaled(static_cast<std::size_t>(scaledWidth) * scaledHeight * 3u);
        avir::CImageResizer<> resizer(8);
        resizer.resizeImage(pixels.data(), width, height, 0, scaled.data(), scaledWidth, scaledHeight, 3, 0);
        pixels = std::move(scaled);
        width  = scaledWidth;
        height = scaledHeight;
    }

    static void AppendBytes(void *context, void *data, int size)
    {
        auto &bytes       = *static_cast<std::vector<std::uint8_t> *>(context);
        const auto *begin = static_cast<const std::uint8_t *>(data);
        bytes.insert(bytes.end(), begin, begin + size);
    }

    Result<JpegImage> CaptureViewport(const App &app, const CaptureInput &in)
    {
        ViewportManager *viewport = FindViewport(app, in.ViewportId->value());
        if (viewport == nullptr || viewport->GetRendererViewport()->GetDisplayBuffer() == nullptr) {
            return ViewportNotFound(in.ViewportId->value());
        }

        const auto &frameBuffer = viewport->GetRendererViewport()->GetDisplayBuffer();
        JpegImage image{{}, frameBuffer->GetWidth(), frameBuffer->GetHeight()};
        std::vector<std::uint8_t> pixels;
        if (!frameBuffer->DownloadColorToU8(pixels)) {
            return ApiFailure{errors::ViewportReadFailed,
                              "TerraForge3D could not read the requested viewport framebuffer."};
        }
        if (const auto &maxDimension = in.MaxDimension.value()) {
            ScaleDown(pixels, image.width, image.height, maxDimension->value());
        }
        if (stbi_write_jpg_to_func(
                AppendBytes, &image.bytes, image.width, image.height, 3, pixels.data(), JpegQuality) == 0) {
            return ApiFailure{errors::JpegEncodeFailed,
                              "TerraForge3D could not encode the requested viewport as JPEG."};
        }
        return image;
    }

} // namespace tf3d::api::viewports
