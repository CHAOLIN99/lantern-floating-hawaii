#pragma once

#include <glm/glm.hpp>

#include <cmath>
#include <cstdint>

namespace sim {

// Integer hash (lowbias32) for deriving per-object random values from a seed.
inline uint32_t hashU32(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

// Uniform value in [0, 1) from a seed.
inline float hash01(uint32_t x) { return static_cast<float>(hashU32(x) >> 8) * (1.0f / 16777216.0f); }

// Uniform point in the unit disk from two uniform values in [0, 1).
inline glm::vec2 diskPoint(float u, float v) {
    const float r = std::sqrt(u);
    const float a = 6.28318530718f * v;
    return {r * std::cos(a), r * std::sin(a)};
}

} // namespace sim
