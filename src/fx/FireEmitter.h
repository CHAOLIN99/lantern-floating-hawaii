#pragma once

#include "Params.h"
#include "fx/ParticleSystem.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <utility>
#include <vector>

namespace sim {
class LanternSim;
}

namespace fx {

struct FireStats {
    static constexpr int kHistory = 240; // flicker samples of the nearest lantern (one per fixed step, 2 s)

    int burning = 0;     // lanterns emitting (flame weight > 0)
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

// Candle flame inside every burning lantern (§6.2). Particles live in lantern-local space, in units
// of the lantern size (the unit lantern of LanternRenderer), so they follow their lantern and keep
// the same teardrop shape on every lantern. They start at the wick, rise with buoyancy along the
// world's up axis (seen from the lantern), swirl in curl noise that grows toward the tip, are pulled
// back toward the axis, and are removed as soon as any part of the sprite would leave the inner box.
// The spawn rate and birth size follow the lantern's flicker.
class FireEmitter {
public:
    // Once per frame, before the fixed steps: applies the pool capacity and picks the burning set
    // (the `Params::Fire::maxLanterns` lanterns nearest the camera).
    void sync(ParticleSystem& particles, const sim::LanternSim& lanterns, const Params& params, glm::vec3 cameraPos);
    // One fixed step ending at time t.
    void step(ParticleSystem& particles, const sim::LanternSim& lanterns, const Params& params, float t, float dt);

    const FireStats& stats() const { return stats_; }

    // Current sprite diameter (lantern sizes): grows to size1 at mid-life, then shrinks to 0.
    static float diameter(const Particle& p);
    // The inner box that holds the flame (lantern-local, unit lantern).
    static float innerHalfWidth();
    static float innerBottom();
    static float innerTop();

private:
    float random01();
    void emit(ParticleSystem& particles, int lantern, uint32_t lanternSeed, float flicker, const Params::Fire& p);

    struct LanternState {
        float accumulator = 0.0f; // fractional particles owed
        float weight = 0.0f;      // flame strength ramping toward 1 (burning) or 0
        bool selected = false;
        uint32_t seed = 0;        // the lantern's seed when last seen (detects respawns)
    };
    std::vector<LanternState> state_;
    std::vector<glm::vec3> localUp_;          // world up in each lantern's frame, this step
    std::vector<std::pair<float, int>> order_; // (squared camera distance, lantern) for the selection
    uint32_t counter_ = 0;
    FireStats stats_;
};

} // namespace fx
