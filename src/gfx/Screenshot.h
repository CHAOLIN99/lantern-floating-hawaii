#pragma once

#include <string>
#include <vector>

namespace gfx {

// Reads the currently bound read framebuffer (width x height, RGB) and writes it as a PNG.
// Parent directories are created as needed. Returns false on failure.
bool saveFramebufferPng(const std::string& path, int width, int height);

// Reads the currently bound read framebuffer as tightly packed top-left-origin RGB8.
// Returns false on failure; `out` is resized to width * height * 3 on success.
bool readFramebufferRgb(int width, int height, std::vector<unsigned char>& out);

// A timestamped file name inside SCREENSHOT_DIR, e.g. ".../screenshot_20261112_221500.png".
std::string timestampedScreenshotPath();

} // namespace gfx
