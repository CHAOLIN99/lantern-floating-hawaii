// GPU twin: shaders/common/waves.glsl (keep the math in the same order so results agree to float rounding).
#include "sim/WaveModel.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace sim {

namespace {

constexpr double kTwoPi = 6.283185307179586;

bool sameWaves(const Params::Waves& a, const Params::Waves& b) {
    return a.count == b.count && a.seed == b.seed && a.amplitudeScale == b.amplitudeScale &&
           a.wavelengthScale == b.wavelengthScale && a.windDirDeg == b.windDirDeg && a.spreadDeg == b.spreadDeg &&
           a.steepness == b.steepness && a.minWavelength == b.minWavelength && a.maxWavelength == b.maxWavelength &&
           a.minAmplitude == b.minAmplitude && a.maxAmplitude == b.maxAmplitude &&
           a.wavelengthJitter == b.wavelengthJitter && a.fadeStartWavelengths == b.fadeStartWavelengths &&
           a.fadeEndWavelengths == b.fadeEndWavelengths;
}

// Same definition as GLSL smoothstep.
float smoothstepf(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

} // namespace

void WaveModel::configure(const Params::Waves& params) {
    if (generated_ && sameWaves(params, built_)) return;
    generate(params);
    built_ = params;
    generated_ = true;
}

void WaveModel::generate(const Params::Waves& p) {
    std::mt19937 rng(p.seed);
    auto rand01 = [&rng]() { return static_cast<float>(rng() >> 8) * (1.0f / 16777216.0f); };

    const int count = std::clamp(p.count, 1, kMaxWaves);
    const float minL = std::max(p.minWavelength, 0.05f);
    const float maxL = std::max(p.maxWavelength, minL);
    const float minA = std::max(p.minAmplitude, 0.0f);
    const float maxA = std::max(p.maxAmplitude, 0.0f);
    const float wind = glm::radians(p.windDirDeg);
    const float spread = glm::radians(p.spreadDeg);
    const float logRatio = std::log(minL / maxL);

    waves_.clear();
    kaSum_ = 0.0f;
    for (int i = 0; i < count; ++i) {
        // Wavelengths spaced evenly in log scale from long to short, each jittered a little.
        const float u = count > 1 ? static_cast<float>(i) / static_cast<float>(count - 1) : 0.0f;
        const float jitter = 1.0f + p.wavelengthJitter * (2.0f * rand01() - 1.0f);
        const float baseL = std::clamp(maxL * std::exp(logRatio * u) * jitter, minL, maxL);
        // The amplitude follows the (jittered) wavelength along the same log curve.
        const float s = logRatio != 0.0f ? std::log(baseL / maxL) / logRatio : 0.0f;
        const float baseA = maxA * std::pow(minA / std::max(maxA, 1e-6f), s);

        GerstnerWave w{};
        const float angle = wind + spread * (2.0f * rand01() - 1.0f);
        w.dir = glm::vec2(std::sin(angle), -std::cos(angle)); // azimuth from -Z toward +X
        w.wavelength = baseL * p.wavelengthScale;
        w.k = static_cast<float>(kTwoPi) / w.wavelength;
        w.omega = std::sqrt(kGravity * w.k);
        w.amplitude = baseA * p.amplitudeScale;
        w.phase = static_cast<float>(kTwoPi) * rand01();
        kaSum_ += w.k * w.amplitude;
        waves_.push_back(w);
    }

    clamped_ = p.steepness * kaSum_ > kMaxSteepnessSum;
    steepness_ = clamped_ ? kMaxSteepnessSum / kaSum_ : p.steepness;
    fadeStart_ = p.fadeStartWavelengths;
    fadeEnd_ = std::max(p.fadeEndWavelengths, p.fadeStartWavelengths + 0.01f);
}

// Phases relative to the origin, wrapped in double precision so the GPU never sees a large omega * t:
// theta_i(x0) = k (D . (x0 - O)) + [k (D . O) + phi - omega t].
WaveModel::Phases WaveModel::phasesAt(float t) const {
    Phases ph{};
    for (size_t i = 0; i < waves_.size(); ++i) {
        const GerstnerWave& w = waves_[i];
        const double dDotO = static_cast<double>(w.dir.x) * origin_.x + static_cast<double>(w.dir.y) * origin_.y;
        double phase = static_cast<double>(w.k) * dDotO + w.phase - static_cast<double>(w.omega) * t;
        phase = std::fmod(phase, kTwoPi);
        if (phase < 0.0) phase += kTwoPi;
        ph[i] = static_cast<float>(phase);
    }
    return ph;
}

// GLSL: waveDistanceFade
float WaveModel::fade(const GerstnerWave& w, float dist) const {
    return 1.0f - smoothstepf(fadeStart_ * w.wavelength, fadeEnd_ * w.wavelength, dist);
}

// GLSL: gerstnerDisplace
glm::vec3 WaveModel::displace(glm::vec2 x0, const Phases& ph) const {
    const glm::vec2 rel = x0 - origin_;
    const float dist = glm::length(rel);
    glm::vec3 p(x0.x, 0.0f, x0.y);
    for (size_t i = 0; i < waves_.size(); ++i) {
        const GerstnerWave& w = waves_[i];
        const float a = w.amplitude * fade(w, dist);
        const float theta = w.k * glm::dot(w.dir, rel) + ph[i];
        const float qa = steepness_ * a * std::cos(theta);
        p.x += qa * w.dir.x;
        p.z += qa * w.dir.y;
        p.y += a * std::sin(theta);
    }
    return p;
}

// GLSL: gerstnerNormal (distance fade on, no footprint fade). Cross product of the exact tangents
// dP/dx0.z x dP/dx0.x of the displacement above.
glm::vec3 WaveModel::normal(glm::vec2 x0, const Phases& ph) const {
    const glm::vec2 rel = x0 - origin_;
    const float dist = glm::length(rel);
    glm::vec3 tx(1.0f, 0.0f, 0.0f);
    glm::vec3 tz(0.0f, 0.0f, 1.0f);
    for (size_t i = 0; i < waves_.size(); ++i) {
        const GerstnerWave& w = waves_[i];
        const float ka = w.k * w.amplitude * fade(w, dist);
        const float theta = w.k * glm::dot(w.dir, rel) + ph[i];
        const float c = std::cos(theta);
        const float qs = steepness_ * ka * std::sin(theta);
        tx += glm::vec3(-qs * w.dir.x * w.dir.x, ka * w.dir.x * c, -qs * w.dir.x * w.dir.y);
        tz += glm::vec3(-qs * w.dir.x * w.dir.y, ka * w.dir.y * c, -qs * w.dir.y * w.dir.y);
    }
    return glm::normalize(glm::cross(tz, tx));
}

glm::vec3 WaveModel::displace(glm::vec2 x0, float t) const { return displace(x0, phasesAt(t)); }

glm::vec3 WaveModel::normal(glm::vec2 x0, float t) const { return normal(x0, phasesAt(t)); }

// GLSL: gerstnerFindRest. Fixed-point search for the rest position that lands on worldXZ.
glm::vec2 WaveModel::findRest(glm::vec2 worldXZ, const Phases& ph) const {
    glm::vec2 x0 = worldXZ;
    for (int i = 0; i < kSearchIterations; ++i) {
        const glm::vec3 p = displace(x0, ph);
        x0 -= glm::vec2(p.x, p.z) - worldXZ;
    }
    return x0;
}

float WaveModel::height(glm::vec2 worldXZ, const Phases& ph) const {
    return displace(findRest(worldXZ, ph), ph).y;
}

WaveSample WaveModel::sample(glm::vec2 worldXZ, float t) const {
    const Phases ph = phasesAt(t);
    const glm::vec2 x0 = findRest(worldXZ, ph);
    const glm::vec3 p = displace(x0, ph);
    WaveSample s{};
    s.height = p.y;
    s.normal = normal(x0, ph);
    s.restXZ = x0;
    s.residual = glm::length(glm::vec2(p.x, p.z) - worldXZ);
    return s;
}

WaveBlock WaveModel::makeBlock(float t) const {
    const Phases ph = phasesAt(t);
    WaveBlock b{};
    b.params = glm::vec4(static_cast<float>(waves_.size()), fadeStart_, fadeEnd_, 0.0f);
    b.origin = glm::vec4(origin_, 0.0f, 0.0f);
    for (size_t i = 0; i < waves_.size(); ++i) {
        const GerstnerWave& w = waves_[i];
        b.dirK[i] = glm::vec4(w.dir, w.k, w.amplitude);
        b.shape[i] = glm::vec4(steepness_, ph[i], w.wavelength, 0.0f);
    }
    return b;
}

} // namespace sim
