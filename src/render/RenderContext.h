#pragma once

#include "Params.h"

#include <glm/glm.hpp>

namespace render {

// Per-frame inputs shared by all scene renderers.
struct RenderContext {
    const Params& params;
    glm::mat4 view;
    glm::mat4 proj;
    glm::mat4 viewProj;
    glm::vec3 cameraPos;
    float time;    // simulation time, s
    int fbWidth;   // framebuffer pixels
    int fbHeight;
};

} // namespace render
