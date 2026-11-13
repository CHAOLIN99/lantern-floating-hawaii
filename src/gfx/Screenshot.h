#pragma once

#include <string>

namespace gfx {

// Reads the currently bound read framebuffer (width x height, RGB) and writes it as a PNG.
// Parent directories are created as needed. Returns false on failure.
bool saveFramebufferPng(const std::string& path, int width, int height);

// A timestamped file name inside SCREENSHOT_DIR, e.g. ".../screenshot_20261112_221500.png".
std::string timestampedScreenshotPath();

} // namespace gfx
