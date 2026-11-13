#pragma once

#include "render/RenderContext.h"

#include <glad/gl.h>
#include <glm/glm.hpp>

#include <cstdint>
#include <utility>
#include <vector>

namespace gfx {
class Shader;
}

namespace render {

// std140 mirror of `uniform LightBlock` in shaders/common/lights.glsl (field comments live there).
struct LightBlock {
    static constexpr int kMaxLights = 16;
    glm::vec4 info;
    glm::vec4 posRadius[kMaxLights];
    glm::vec4 colorIntensity[kMaxLights];
};
static_assert(sizeof(LightBlock) == (1 + 2 * LightBlock::kMaxLights) * sizeof(glm::vec4),
              "LightBlock must stay tightly packed vec4s");

struct LightStats {
    int active = 0;           // lights in the block this frame
    int candidates = 0;       // lit lanterns that could have been chosen
    float nearest = 0.0f;     // m from the camera
    float farthest = 0.0f;    // of the chosen lights
    float cutoff = 0.0f;      // distance of the first lantern left out (0: none left out)
    float weightSum = 0.0f;   // sum of the selection weights (= active when nothing is fading)
    float meanIntensity = 0.0f;
    float minFlicker = 0.0f, maxFlicker = 0.0f; // glow of the chosen lanterns
};

// Picks the nearest lit lanterns as point lights (§7.5) and uploads them in the LightBlock UBO.
// A light's position is a point inside its paper body, its intensity follows the same glow as the
// paper. Lights fade out continuously as they approach the distance of the first lantern that
// was not chosen, so a lantern entering or leaving the set never pops.
class LightManager {
public:
    static constexpr GLuint kBinding = 2;

    LightManager() = default;
    ~LightManager();
    LightManager(const LightManager&) = delete;
    LightManager& operator=(const LightManager&) = delete;

    void init();
    // Chooses this frame's lights and uploads the block. Call before any pass that includes common/lights.glsl.
    void update(const RenderContext& ctx);

    // Connects a shader that includes common/lights.glsl to the LightBlock binding point.
    static void attach(gfx::Shader& shader);

    const LightStats& stats() const { return stats_; }

private:
    GLuint ubo_ = 0;
    std::vector<std::pair<float, uint32_t>> candidates_; // (distance to the camera, lantern index)
    LightBlock block_{};
    LightStats stats_;
};

} // namespace render
