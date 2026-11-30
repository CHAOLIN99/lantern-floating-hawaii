#pragma once

#include "Params.h"

#include <glm/glm.hpp>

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
    int fbWidth;   // framebuffer pixels
    int fbHeight;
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
