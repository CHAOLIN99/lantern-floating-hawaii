#include "gfx/Screenshot.h"

#include "gfx/GLCheck.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <cstdio>
#include <ctime>
#include <filesystem>
#include <system_error>
#include <vector>

namespace gfx {

bool readFramebufferRgb(int width, int height, std::vector<unsigned char>& out) {
    if (width <= 0 || height <= 0) return false;

    const size_t rowBytes = static_cast<size_t>(width) * 3;
    std::vector<unsigned char> pixels(rowBytes * static_cast<size_t>(height));
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    if (!checkGLError("glReadPixels", __FILE__, __LINE__)) return false;

    // GL rows start at the bottom; top-left origin is what PNG and ffmpeg rawvideo expect.
    out.resize(pixels.size());
    for (int y = 0; y < height; ++y) {
        const unsigned char* src = pixels.data() + static_cast<size_t>(height - 1 - y) * rowBytes;
        std::copy(src, src + rowBytes, out.data() + static_cast<size_t>(y) * rowBytes);
    }
    return true;
}

bool saveFramebufferPng(const std::string& path, int width, int height) {
    if (width <= 0 || height <= 0) return false;

    std::filesystem::path p(path);
    if (p.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(p.parent_path(), ec);
    }

    std::vector<unsigned char> flipped;
    if (!readFramebufferRgb(width, height, flipped)) return false;

    const size_t rowBytes = static_cast<size_t>(width) * 3;
    if (!stbi_write_png(path.c_str(), width, height, 3, flipped.data(), static_cast<int>(rowBytes))) {
        std::fprintf(stderr, "[Screenshot] failed to write %s\n", path.c_str());
        return false;
    }
    std::printf("[Screenshot] saved %s (%dx%d)\n", path.c_str(), width, height);
    return true;
}

std::string timestampedScreenshotPath() {
    std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_r(&now, &local);
    char name[64];
    std::strftime(name, sizeof(name), "screenshot_%Y%m%d_%H%M%S.png", &local);
    return (std::filesystem::path(SCREENSHOT_DIR) / name).string();
}

} // namespace gfx
