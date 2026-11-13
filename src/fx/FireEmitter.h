#pragma once

#include "Params.h"
#include "fx/LodManager.h"
#include "fx/ParticleSystem.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace sim {
class LanternSim;
}

namespace fx {

struct FireStats {
    static constexpr int kHistory = 240; // flicker samples of the nearest lantern (one per fixed step, 2 s)

    int burning = 0;     // lanterns with fireWeight > 0
    float stepMs = 0.0f; // CPU time of the last fire step (update + emission)
    // Containment check over the particles alive after the last step, as fractions of the limits
    // (<= 1 means every sprite lies inside the lantern's inner box): sideways reach of the sprite
    // edge vs. the frame's inner face, and its top vs. the top of the paper.
    float maxReachSide = 0.0f;
    float maxReachTop = 0.0f;
    int nearestLantern = -1;      // the lantern whose flicker is recorded
    float nearestDistance = 0.0f; // m
    float flickerHistory[kHistory] = {};
    int historyOffset = 0;
    int historyCount = 0;
};

// Candle flame inside near- and mid-tier lanterns (§6.2). Particles live in lantern-local space, in
// units of the lantern size, so they follow their lantern. Near-tier lanterns use the full spawn
// rate; mid-tier ones use Params::Lod::midSpawnRate with bigger sprites. The LodManager supplies
// the per-lantern weights (blended over 0.5 s).
class FireEmitter {
public:
    // Once per frame, before the fixed steps: applies the shared pool capacity.
    void sync(ParticleSystem& particles, const Params& params);
    // One fixed step ending at time t. `lod` must already have been stepped for this dt.
    void step(ParticleSystem& particles, const sim::LanternSim& lanterns, const LodManager& lod,
              const Params& params, float t, float dt);

    const FireStats& stats() const { return stats_; }

    // Current sprite diameter (lantern sizes): grows to size1 at mid-life, then shrinks to 0.
    static float diameter(const Particle& p);
    static float innerHalfWidth();
    static float innerBottom();
    static float innerTop();

private:
    float random01();
    void emit(ParticleSystem& particles, int lantern, uint32_t lanternSeed, float flicker, float spriteScale,
              const Params::Fire& p);

    struct LanternState {
        float accumulator = 0.0f;
        uint32_t seed = 0;
    };
    std::vector<LanternState> state_;
    std::vector<glm::vec3> localUp_;
    uint32_t counter_ = 0;
    FireStats stats_;
};

} // namespace fx
