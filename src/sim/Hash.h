#pragma once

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

} // namespace sim
