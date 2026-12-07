#pragma once

#include "Params.h"
#include "gfx/GLPlatform.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace fx {
class ParticleSystem;
}
namespace sim {
class FlowField;
class LanternSim;
class RippleSim;
class WaveModel;
} // namespace sim

namespace render {

// Web-only cap on the offscreen HDR scene (and bloom/reflection derived from it). ~1920×1080.
// Measured natively on Apple M4 (orbit camera, median of 3): 0.92 MP → 8.2 ms GPU; 2.07 MP →
// 14.2 ms (~58 fps); 3.92 MP (1440×900@2 web canvas) → 20.7 ms (~42 fps). The Emscripten GLFW
// port can only size the canvas at full DPR or 1×, so the canvas stays full density and the
// budget is applied here. Desktop never caps: render size equals the output framebuffer.
inline constexpr int kWebScenePixelBudget = 1920 * 1080;

// Sets renderW/H to outW/H, or on the web build scales both by sqrt(budget/(w*h)) when over
// budget (rounded, aspect kept, at least 1×1). Desktop is a no-op copy.
inline void sceneRenderSize(int outW, int outH, int& renderW, int& renderH) {
    renderW = outW;
    renderH = outH;
    if constexpr (!gfx::kWebGL) return;
    if (outW <= 0 || outH <= 0) return;
    const long long pixels = static_cast<long long>(outW) * static_cast<long long>(outH);
    if (pixels <= kWebScenePixelBudget) return;
    const double s = std::sqrt(static_cast<double>(kWebScenePixelBudget) / static_cast<double>(pixels));
    renderW = std::max(1, static_cast<int>(std::lround(static_cast<double>(outW) * s)));
    renderH = std::max(1, static_cast<int>(std::lround(static_cast<double>(outH) * s)));
}

// Per-frame inputs shared by all scene renderers.
struct RenderContext {
    const Params& params;
    const sim::WaveModel& waves; // origin already set to this frame's camera XZ
    const sim::FlowField& flow;
    const sim::LanternSim& lanterns;
    const fx::ParticleSystem& particles;
    const sim::RippleSim& ripples;
    glm::mat4 view;
    glm::mat4 proj;
    glm::mat4 viewProj;
    glm::vec3 cameraPos;
    float time;    // simulation time, s
    int fbWidth;   // scene render pixels (HDR / bloom / reflection base)
    int fbHeight;
    int outWidth;  // default-framebuffer / canvas pixels (final composite target)
    int outHeight;
    // World-space plane for gl_ClipDistance[0] (geometry with dot(plane, (p, 1)) < 0 is removed while
    // GL_CLIP_DISTANCE0 is enabled). Only the mirrored reflection pass enables it.
    glm::vec4 clipPlane{0.0f, 0.0f, 0.0f, 1.0f};
    bool mirrored = false; // view mirrored about y = 0 (reflection pass)
};

// Camera forward projected on the water plane (unit length); `fallback` when looking straight down.
inline glm::vec2 viewForwardXZ(const glm::mat4& view, glm::vec2 fallback) {
    const glm::vec2 f(-view[0][2], -view[2][2]);
    const float len = glm::length(f);
    return len > 1e-4f ? f / len : fallback;
}

} // namespace render
