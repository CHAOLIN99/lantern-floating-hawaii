#pragma once

// 3D simplex noise with analytic derivatives. GPU twin: simplex3() in shaders/common/noise.glsl.
// Both use the same lattice hash (lowbias32 on the integer cell), simplex ordering, gradient
// table, and kernel, so they agree to float rounding; change both together.

#include <glm/glm.hpp>

#include <cstdint>

namespace sim {

struct NoiseSample {
    float value;     // roughly in [-1, 1]
    glm::vec3 grad;  // analytic gradient d value / d p
    float laplaceXY; // d2/dx2 + d2/dy2 (the first two components only), CPU only
};

NoiseSample simplex3(glm::vec3 p, uint32_t seed);

} // namespace sim
