#pragma once

// Surface current (§5.2). GPU twin: shaders/common/flow.glsl (used by the debug arrows and the
// CPU-vs-GPU flow check); velocity() there mirrors velocity() here, change both together.

#include "Params.h"

#include <glm/glm.hpp>

#include <cstdint>

namespace sim {

class WaveModel;

struct FlowSample {
    glm::vec2 velocity; // horizontal current (x, z), m/s
    float vorticity;    // vertical vorticity du_x/dz - du_z/dx, rad/s (positive = counter-clockwise seen from above)
};

// u(x, t) = U_drift + S * curl(psi(x f, z f, t tau)) + u_stokes, with psi = sim::simplex3 and the
// 2D curl (dpsi/dz, -dpsi/dx), which is divergence-free. S = s / kCurlRms, so `curlStrength` is
// the rms swirl speed. The drift and the Stokes drift are uniform, so only the swirl has vorticity.
class FlowField {
public:
    // rms of |(dpsi/dZ, -dpsi/dX)| in noise units, measured over 400k random samples of simplex3.
    static constexpr float kCurlRms = 2.45f;

    // Call once per frame (after the waves are configured): picks up the flow parameters and
    // recomputes the Stokes drift sum(omega k A^2 D) of the current wave set.
    void configure(const Params::Flow& params, const WaveModel& waves);

    glm::vec2 velocity(glm::vec2 xz, float t) const;
    FlowSample sample(glm::vec2 xz, float t) const;

    glm::vec2 driftDirection() const { return driftDir_; }
    glm::vec2 drift() const { return driftDir_ * params_.driftSpeed; }
    glm::vec2 stokes() const { return stokes_; }
    // Uniform part of the current (drift + Stokes); the swirl averages to zero around it.
    glm::vec2 uniformVelocity() const { return drift() + stokes_; }

    // Values shared with flow.glsl.
    float frequency() const { return params_.curlFrequency; }
    float curlScale() const { return params_.curlStrength / kCurlRms; }
    float timeCoord(float t) const { return t * params_.curlTimeScale; }
    uint32_t seed() const { return params_.curlSeed; }

private:
    Params::Flow params_{};
    glm::vec2 driftDir_{0.0f, -1.0f};
    glm::vec2 stokes_{0.0f};
};

} // namespace sim
