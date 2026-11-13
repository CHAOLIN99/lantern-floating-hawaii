// GPU twin: shaders/common/flow.glsl.
#include "sim/FlowField.h"

#include "sim/Noise.h"
#include "sim/WaveModel.h"

#include <cmath>

namespace sim {

void FlowField::configure(const Params::Flow& params, const WaveModel& waves) {
    params_ = params;
    const float a = glm::radians(params.driftDirDeg);
    driftDir_ = glm::vec2(std::sin(a), -std::cos(a)); // azimuth from -Z toward +X
    stokes_ = glm::vec2(0.0f);
    for (const GerstnerWave& w : waves.waves()) stokes_ += w.omega * w.k * w.amplitude * w.amplitude * w.dir;
    stokes_ *= params.stokesMultiplier;
}

glm::vec2 FlowField::velocity(glm::vec2 xz, float t) const { return sample(xz, t).velocity; }

// flow.glsl: flowVelocity (the velocity part)
FlowSample FlowField::sample(glm::vec2 xz, float t) const {
    const NoiseSample n = simplex3(glm::vec3(xz * frequency(), timeCoord(t)), seed());
    FlowSample s{};
    s.velocity = uniformVelocity() + curlScale() * glm::vec2(n.grad.y, -n.grad.x);
    // u_x = S psi_Z, u_z = -S psi_X (noise-space derivatives, each world derivative adds a factor f):
    // du_x/dz - du_z/dx = S f (psi_ZZ + psi_XX).
    s.vorticity = curlScale() * frequency() * n.laplaceXY;
    return s;
}

} // namespace sim
