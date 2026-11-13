#pragma once

#include "Params.h"

#include <glm/glm.hpp>

namespace fx {
class ParticleSystem;
}
namespace sim {
class FlowField;
class LanternSim;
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
    glm::mat4 view;
    glm::mat4 proj;
    glm::mat4 viewProj;
    glm::vec3 cameraPos;
    float time;    // simulation time, s
    int fbWidth;   // framebuffer pixels
    int fbHeight;
};

} // namespace render
