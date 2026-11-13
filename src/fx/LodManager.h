#pragma once

#include "Params.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <utility>
#include <vector>

namespace sim {
class LanternSim;
}

namespace fx {

struct LodStats {
    int nearCount = 0; // lanterns with nearWeight > 0
    int midCount = 0;
    int farCount = 0;
    int targetNear = 0; // assigned this frame (before blending)
    int targetMid = 0;
    int targetFar = 0;
};

// Per-lantern distance LOD (§6.4). Once per frame `sync` picks the nearest `nearCount` as Near, the
// next `midCount` as Mid, and the rest as Far. `step` blends the three weights over `blendTime` so
// changing tiers (or the counts in the UI) does not pop. Fire uses near+mid, smoke uses near only,
// and the far-tier glow billboard uses far.
class LodManager {
public:
    enum class Tier : int { Far = 0, Mid = 1, Near = 2 };

    void sync(const sim::LanternSim& lanterns, const Params& params, glm::vec3 cameraPos);
    void step(float dt, const Params::Lod& lod);

    float nearWeight(int lantern) const;
    float midWeight(int lantern) const;
    float farWeight(int lantern) const;
    // Combined fire emission weight (near at full rate, mid scaled in FireEmitter).
    float fireWeight(int lantern) const { return nearWeight(lantern) + midWeight(lantern); }

    const LodStats& stats() const { return stats_; }
    int lanternCount() const { return static_cast<int>(state_.size()); }

    struct State {
        Tier target = Tier::Far;
        float nearW = 0.0f;
        float midW = 0.0f;
        float farW = 1.0f;
        uint32_t seed = 0;
    };

private:
    std::vector<State> state_;
    std::vector<std::pair<float, int>> order_;
    LodStats stats_;
};

} // namespace fx
