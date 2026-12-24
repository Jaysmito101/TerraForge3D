#include "ExportTexture.h"
#include "GLUtils.h"
#include "Profiler.h"

#include <stb/stb_image_write.h>

namespace tf3d::base
{

    void ExportTexture(int fbo, std::string path, int w, int h)
    {
        TF3D_PROFILE_SCOPE_DOMAIN("export/viewport", PerformanceMonitor::Domain::Io);
        if (path.size() < 3) {
            return;
        }

        if (path.find(".png") == std::string::npos) {
            path += ".png";
        }

        std::vector<uint8_t> pixels;
        {
            TF3D_PROFILE_SCOPE_DOMAIN("export/viewport/readback", PerformanceMonitor::Domain::Wait);
            TF3D_PROFILE_VALUE_DOMAIN("readback/export-bytes", static_cast<uint64_t>(w) * static_cast<uint64_t>(h) * 3ull,
                                      static_cast<uint64_t>(w), static_cast<uint64_t>(h),
                                      PerformanceMonitor::Domain::Wait);
            TF3D_PROFILE_GPU_SCOPE("export/viewport/readback/gpu");
            pixels = ReadFramebufferRGB8(fbo, w, h);
        }
        if (!pixels.empty())
            stbi_write_png(path.c_str(), w, h, 3, pixels.data(), w * 3);
    }

} // namespace tf3d::base
