#include "sim/Flicker.h"

#include "sim/Hash.h"

#include <algorithm>
#include <cmath>

namespace sim {

namespace {

constexpr float kPi = 3.14159265359f;
constexpr int kOctaves = 4;
constexpr float kSlowFreq = 3.1f;  // §5.5
constexpr float kFastFreq = 11.7f;
constexpr float kSlowAmp = 0.12f;
constexpr float kFastAmp = 0.06f;
constexpr float kFastSeedScale = 1.7f;
constexpr float kSeedRange = 1000.0f; // noise offset range picked by the seed
constexpr uint32_t kOffsetSalt = 0x2c1b3c6du;
constexpr uint32_t kRateSalt = 0x297a2d39u;
constexpr uint32_t kGustSalt = 0x5bd1e995u;

// 1D value noise in [-1, 1]: a hash per integer lattice point, smoothstep interpolation.
float valueNoise1(float x) {
    const float i = std::floor(x);
    const float f = x - i;
    const float u = f * f * (3.0f - 2.0f * f);
    const auto k = static_cast<uint32_t>(static_cast<int32_t>(i));
    const float a = hash01(k);
    const float b = hash01(k + 1u);
    return 2.0f * (a + (b - a) * u) - 1.0f;
}

// Fractal sum normalized to [-1, 1].
float fbm1(float x) {
    float sum = 0.0f, amp = 0.5f, norm = 0.0f;
    for (int o = 0; o < kOctaves; ++o) {
        sum += amp * valueNoise1(x);
        norm += amp;
        x = x * 2.0f + 17.0f; // the shift decorrelates the octaves' lattices
        amp *= 0.5f;
    }
    return sum / norm;
}

} // namespace

float Flicker::gustInterval(uint32_t seed, uint32_t index, const Params::Flicker& p) {
    const float lo = std::max(p.gustIntervalMin, 0.1f);
    const float hi = std::max(p.gustIntervalMax, lo);
    const float mean = lo + (hi - lo) * hash01(seed ^ kRateSalt);
    const float u = hash01(hashU32(seed ^ kGustSalt) + index);
    return std::max(-mean * std::log(1.0f - u), p.gustDuration); // exponential: Poisson events
}

float Flicker::evaluate(const FlickerState& s, uint32_t seed, float t, const Params::Flicker& p) {
    const float offset = kSeedRange * hash01(seed ^ kOffsetSalt);
    const float noise = kSlowAmp * fbm1(t * kSlowFreq * p.speed + offset) +
                        kFastAmp * fbm1(t * kFastFreq * p.speed + offset * kFastSeedScale);
    float gust = 0.0f;
    if (inGust(s, t, p) && p.gustDuration > 0.0f) {
        gust = -p.gustDepth * std::sin(kPi * (t - s.gustStart) / p.gustDuration);
    }
    return std::clamp(p.base + p.amplitude * noise + gust, kMin, kMax);
}

void Flicker::reset(FlickerState& s, uint32_t seed, float t, const Params::Flicker& p) {
    s = FlickerState{};
    s.nextGust = t + gustInterval(seed, 0, p);
    s.value = evaluate(s, seed, t, p);
    s.glow = s.value;
}

void Flicker::update(FlickerState& s, uint32_t seed, float t, float dt, const Params::Flicker& p) {
    if (t >= s.nextGust) {
        s.gustStart = s.nextGust;
        ++s.gustCount;
        s.nextGust = std::max(s.nextGust + gustInterval(seed, s.gustCount, p), t);
    }
    s.value = evaluate(s, seed, t, p);
    const float k = p.glowSmoothing > 0.0f ? 1.0f - std::exp(-dt / p.glowSmoothing) : 1.0f;
    s.glow += (s.value - s.glow) * k;
}

} // namespace sim
