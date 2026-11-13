#pragma once

#include "Params.h"
#include "fx/LodManager.h"
#include "fx/ParticleSystem.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace sim {
class FlowField;
class LanternSim;
struct Lantern;
}

namespace fx {

struct SmokeStats {
    int emitting = 0; // lanterns with nearWeight > 0 that are spawning
    int alive = 0;    // smoke particles after the last step
    float stepMs = 0.0f;
};

// Thin smoke wisps from the top of near-tier lanterns (§6.3). Particles live in world space so they
// trail behind drifting lanterns. Spawn rate rises when the flame dips (1.3 − flicker).
class SmokeEmitter {
public:
    void step(ParticleSystem& particles, const sim::LanternSim& lanterns, const LodManager& lod,
              const sim::FlowField& flow, const Params& params, float t, float dt);

    const SmokeStats& stats() const { return stats_; }

    // Diameter in meters: lerps size0 → size1 over life.
    static float diameter(const Particle& p);
    // Alpha scale in [0, 1] before maxAlpha: fades in, peaks, fades out.
    static float alpha(const Particle& p);

private:
    float random01();
    void emit(ParticleSystem& particles, const sim::Lantern& lantern, int index, const Params::Smoke& p);

    struct LanternState {
        float accumulator = 0.0f;
        uint32_t seed = 0;
    };
    std::vector<LanternState> state_;
    uint32_t counter_ = 0;
    SmokeStats stats_;
};

} // namespace fx
