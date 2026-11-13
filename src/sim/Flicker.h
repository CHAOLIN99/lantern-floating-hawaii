#pragma once

#include "Params.h"

#include <cstdint>

namespace sim {

// Per-lantern flicker state (§5.5).
struct FlickerState {
    float value = 1.0f;       // f(t), in [kMin, kMax]
    float glow = 1.0f;        // f smoothed over Params::Flicker::glowSmoothing (drives the paper glow)
    float gustStart = -1e9f;  // sim time when the current (or last) gust began, s
    float nextGust = 0.0f;    // sim time of the next gust, s
    uint32_t gustCount = 0;   // gusts so far (also indexes the per-lantern random sequence)
};

// f = base + amplitude (0.12 fbm1(t 3.1 speed + o1) + 0.06 fbm1(t 11.7 speed + o2)) + gust, where the
// offsets come from the lantern's seed and a gust is a rare 0.3 s dip (Poisson events). One value per
// lantern drives the fire spawn rate and size, and (smoothed) the paper glow.
class Flicker {
public:
    static constexpr float kMin = 0.6f;
    static constexpr float kMax = 1.2f;

    // Starts a lantern's flicker at time t: f and the glow set to their current value, first gust scheduled.
    static void reset(FlickerState& s, uint32_t seed, float t, const Params::Flicker& p);
    static void update(FlickerState& s, uint32_t seed, float t, float dt, const Params::Flicker& p);
    // f(t) without the smoothing (gust taken from the state).
    static float evaluate(const FlickerState& s, uint32_t seed, float t, const Params::Flicker& p);
    static bool inGust(const FlickerState& s, float t, const Params::Flicker& p) {
        return t >= s.gustStart && t < s.gustStart + p.gustDuration;
    }

private:
    static float gustInterval(uint32_t seed, uint32_t index, const Params::Flicker& p);
};

} // namespace sim
