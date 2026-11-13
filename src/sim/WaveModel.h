#pragma once

// CPU side of the Gerstner ocean. GPU twin: shaders/common/waves.glsl. Every formula here
// (fade, phase, displacement, normal, rest-position search) has a line-by-line counterpart there;
// change both together.

#include "Params.h"

#include <glm/glm.hpp>

#include <array>
#include <vector>

namespace sim {

struct GerstnerWave {
    glm::vec2 dir;    // unit travel direction in XZ
    float wavelength; // m
    float k;          // wavenumber 2 pi / wavelength
    float omega;      // angular frequency sqrt(g k)
    float amplitude;  // m
    float phase;      // random phase offset, rad
};

struct WaveSample {
    float height;     // surface height above y = 0 at the queried XZ, m
    glm::vec3 normal; // unit surface normal there
    glm::vec2 restXZ; // rest position x0 whose displaced point lies over the query
    float residual;   // horizontal distance still left between P(x0) and the query after the search, m
};

// std140 mirror of `uniform WaveBlock` in shaders/common/waves.glsl (field comments live there).
struct WaveBlock {
    static constexpr int kMaxWaves = 16;
    glm::vec4 params;
    glm::vec4 origin;
    glm::vec4 dirK[kMaxWaves];
    glm::vec4 shape[kMaxWaves];
};
static_assert(sizeof(WaveBlock) == (2 + 2 * WaveBlock::kMaxWaves) * sizeof(glm::vec4),
              "WaveBlock must stay tightly packed vec4s");

class WaveModel {
public:
    static constexpr int kMaxWaves = WaveBlock::kMaxWaves;
    static constexpr int kSearchIterations = 3;     // GLSL: WAVE_SEARCH_ITERATIONS
    static constexpr float kMaxSteepnessSum = 0.9f; // sum(Q k A) limit that keeps the surface from looping
    static constexpr float kGravity = 9.81f;

    using Phases = std::array<float, kMaxWaves>;

    // Regenerates the wave set if any wave parameter changed since the last call.
    void configure(const Params::Waves& params);

    // Center of the distance fade and the local frame the phases are expressed in (the camera XZ).
    // Moving it changes only the fade; the wave pattern itself is anchored in world space.
    void setOrigin(glm::vec2 xz) { origin_ = xz; }
    glm::vec2 origin() const { return origin_; }

    // Height and normal of the surface above world position `worldXZ` at time `t` (§5.1 search).
    WaveSample sample(glm::vec2 worldXZ, float t) const;
    // Per-wave phases at time `t`. Many queries at the same time can share one result.
    Phases phasesAt(float t) const;
    // Surface height above `worldXZ` (same search as sample(), without the normal).
    float height(glm::vec2 worldXZ, const Phases& ph) const;
    // Displaced surface point for rest position x0 (GLSL: gerstnerDisplace).
    glm::vec3 displace(glm::vec2 x0, float t) const;
    // Analytic geometric normal at rest position x0 (GLSL: gerstnerNormal with distance fade).
    glm::vec3 normal(glm::vec2 x0, float t) const;

    // Uniform block for time `t`, matching the current origin.
    WaveBlock makeBlock(float t) const;

    const std::vector<GerstnerWave>& waves() const { return waves_; }
    float steepness() const { return steepness_; }           // Q after the clamp
    float steepnessSum() const { return steepness_ * kaSum_; } // sum(Q k A) after the clamp
    bool steepnessClamped() const { return clamped_; }

private:
    void generate(const Params::Waves& p);
    glm::vec2 findRest(glm::vec2 worldXZ, const Phases& ph) const;
    float fade(const GerstnerWave& w, float dist) const;
    glm::vec3 displace(glm::vec2 x0, const Phases& ph) const;
    glm::vec3 normal(glm::vec2 x0, const Phases& ph) const;

    Params::Waves built_{};
    bool generated_ = false;
    std::vector<GerstnerWave> waves_;
    float steepness_ = 0.0f;
    float kaSum_ = 0.0f;
    bool clamped_ = false;
    float fadeStart_ = 0.0f;
    float fadeEnd_ = 0.0f;
    glm::vec2 origin_{0.0f};
};

} // namespace sim
