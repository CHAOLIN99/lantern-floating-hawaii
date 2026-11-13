// GPU twin: simplex3() in shaders/common/noise.glsl (same steps in the same order).
#include "sim/Noise.h"

#include "sim/Hash.h"

namespace sim {

namespace {

constexpr float kSkew = 1.0f / 3.0f;   // F3
constexpr float kUnskew = 1.0f / 6.0f; // G3
// Kernel radius^2. 0.5 (not the common 0.6) keeps the kernels inside their simplices, so the
// noise and its gradient are continuous across simplex boundaries.
constexpr float kRadius2 = 0.5f;
constexpr float kValueScale = 76.0f; // brings the value to about [-1, 1] (measured max |value| 0.99)

// The 12 cube-edge gradients (GLSL: SIMPLEX_GRADIENTS).
const glm::vec3 kGradients[12] = {{1, 1, 0}, {-1, 1, 0}, {1, -1, 0}, {-1, -1, 0}, {1, 0, 1}, {-1, 0, 1},
                                  {1, 0, -1}, {-1, 0, -1}, {0, 1, 1}, {0, -1, 1}, {0, 1, -1}, {0, -1, -1}};

// GLSL step(edge, x).
float stepf(float edge, float x) { return x < edge ? 0.0f : 1.0f; }

uint32_t latticeHash(glm::vec3 cell, uint32_t seed) {
    const auto ix = static_cast<uint32_t>(static_cast<int32_t>(cell.x));
    const auto iy = static_cast<uint32_t>(static_cast<int32_t>(cell.y));
    const auto iz = static_cast<uint32_t>(static_cast<int32_t>(cell.z));
    return hashU32(ix + hashU32(iy + hashU32(iz + seed)));
}

} // namespace

NoiseSample simplex3(glm::vec3 p, uint32_t seed) {
    // Skew to find the cell, then pick the simplex by ranking the offsets inside it.
    const glm::vec3 cell = glm::floor(p + (p.x + p.y + p.z) * kSkew);
    const glm::vec3 x0 = p - cell + (cell.x + cell.y + cell.z) * kUnskew;
    const glm::vec3 g(stepf(x0.y, x0.x), stepf(x0.z, x0.y), stepf(x0.x, x0.z));
    const glm::vec3 l = 1.0f - g;
    const glm::vec3 lzxy(l.z, l.x, l.y);
    const glm::vec3 corners[4] = {glm::vec3(0.0f), glm::min(g, lzxy), glm::max(g, lzxy), glm::vec3(1.0f)};

    NoiseSample s{0.0f, glm::vec3(0.0f), 0.0f};
    for (int c = 0; c < 4; ++c) {
        const glm::vec3 d = x0 - corners[c] + static_cast<float>(c) * kUnskew;
        const float t = kRadius2 - glm::dot(d, d);
        if (t <= 0.0f) continue;
        const glm::vec3 grad = kGradients[latticeHash(cell + corners[c], seed) % 12u];
        const float gd = glm::dot(grad, d);
        const float t2 = t * t;
        const float t3 = t2 * t;
        const float t4 = t2 * t2;
        s.value += t4 * gd;
        s.grad += t4 * grad - 8.0f * t3 * gd * d;
        s.laplaceXY += -16.0f * t3 * (grad.x * d.x + grad.y * d.y) + 48.0f * t2 * gd * (d.x * d.x + d.y * d.y) -
                       16.0f * t3 * gd;
    }
    s.value *= kValueScale;
    s.grad *= kValueScale;
    s.laplaceXY *= kValueScale;
    return s;
}

} // namespace sim
