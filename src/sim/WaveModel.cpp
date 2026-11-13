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
           a.wavelengthJitter == b.wavelengthJitter && a.windSpeed == b.windSpeed &&
           a.jonswapGamma == b.jonswapGamma && a.spectrumScale == b.spectrumScale &&
           a.fadeStartWavelengths == b.fadeStartWavelengths && a.fadeEndWavelengths == b.fadeEndWavelengths;
}

// Same definition as GLSL smoothstep.
float smoothstepf(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Fully developed JONSWAP / Pierson–Moskowitz-style peak frequency (rad/s) from U10.
float jonswapPeakOmega(float windSpeed) {
    const float U = std::max(windSpeed, 0.5f);
    return 0.877f * WaveModel::kGravity / U;
}

// One-sided JONSWAP spectrum S(ω) [m² s / rad].
float jonswapS(float omega, float omegaPeak, float gamma) {
    const float w = std::max(omega, 1e-4f);
    const float wp = std::max(omegaPeak, 1e-4f);
    const float alpha = 0.0081f;
    const float sigma = (w <= wp) ? 0.07f : 0.09f;
    const float r = std::exp(-((w - wp) * (w - wp)) / (2.0f * sigma * sigma * wp * wp));
    const float g = WaveModel::kGravity;
    const float pm = alpha * g * g / std::pow(w, 5.0f) * std::exp(-1.25f * std::pow(wp / w, 4.0f));
    return pm * std::pow(std::max(gamma, 1.0f), r);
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
    const float maxA = std::max(p.maxAmplitude, minA);
    const float wind = glm::radians(p.windDirDeg);
    const float spread = glm::radians(std::clamp(p.spreadDeg, 0.0f, 90.0f));
    const float logMin = std::log(minL);
    const float logMax = std::log(maxL);
    const float omegaPeak = jonswapPeakOmega(p.windSpeed);
    const float energy = std::max(p.spectrumScale, 0.0f) * std::max(p.amplitudeScale, 0.0f);

    // Provisional wavelengths (log-uniform + jitter), then amplitudes from Δω · S(ω).
    std::vector<float> lambdas(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) {
        const float u = count > 1 ? (static_cast<float>(i) + rand01()) / static_cast<float>(count) : 0.5f;
        const float jitter = 1.0f + p.wavelengthJitter * (2.0f * rand01() - 1.0f);
        lambdas[static_cast<size_t>(i)] =
            std::clamp(std::exp(logMin + (logMax - logMin) * u) * jitter, minL, maxL) * p.wavelengthScale;
    }
    std::sort(lambdas.begin(), lambdas.end(), std::greater<float>());

    waves_.clear();
    kaSum_ = 0.0f;
    for (int i = 0; i < count; ++i) {
        const float L = lambdas[static_cast<size_t>(i)];
        const float k = static_cast<float>(kTwoPi) / L;
        const float omega = std::sqrt(kGravity * k);

        // Frequency bin width from neighbouring wavelengths (log spacing → uneven Δω).
        float dOmega = 0.0f;
        if (count == 1) {
            dOmega = omega * 0.25f;
        } else if (i == 0) {
            const float o1 = std::sqrt(kGravity * static_cast<float>(kTwoPi) / lambdas[1]);
            dOmega = std::abs(omega - o1);
        } else if (i == count - 1) {
            const float o0 = std::sqrt(kGravity * static_cast<float>(kTwoPi) / lambdas[static_cast<size_t>(i - 1)]);
            dOmega = std::abs(o0 - omega);
        } else {
            const float o0 = std::sqrt(kGravity * static_cast<float>(kTwoPi) / lambdas[static_cast<size_t>(i - 1)]);
            const float o1 = std::sqrt(kGravity * static_cast<float>(kTwoPi) / lambdas[static_cast<size_t>(i + 1)]);
            dOmega = 0.5f * std::abs(o0 - o1);
        }
        dOmega = std::max(dOmega, omega * 1e-3f);

        // Discrete amplitude from the directional spectrum slice: A = √(2 S(ω) Δω).
        // Direction is sampled separately with a cos² lobe, so S here is the omnidirectional density.
        const float S = jonswapS(omega, omegaPeak, p.jonswapGamma);
        float A = energy * std::sqrt(std::max(2.0f * S * dOmega, 0.0f));
        // Cap short-wave slope: JONSWAP bins at λ ≲ 1.5 m keep similar kA to the swell and read as
        // bright contour sparkle when fully resolved. Detail normals cover that band instead.
        const float shortT = smoothstepf(0.4f, 1.8f, L);
        A *= 0.2f + 0.8f * shortT;
        A = std::clamp(A, minA, maxA);

        GerstnerWave w{};
        // Direction: rejection sample in ±spread with weight cos²(θ − wind).
        float angle = wind;
        if (spread >= 1e-4f) {
            for (int attempt = 0; attempt < 64; ++attempt) {
                const float theta = spread * (2.0f * rand01() - 1.0f);
                const float c = std::cos(theta);
                if (rand01() <= c * c) {
                    angle = wind + theta;
                    break;
                }
            }
        }
        w.dir = glm::vec2(std::sin(angle), -std::cos(angle)); // azimuth from -Z toward +X
        w.wavelength = L;
        w.k = k;
        w.omega = omega;
        w.amplitude = A;
        w.phase = static_cast<float>(kTwoPi) * rand01();
        kaSum_ += w.k * w.amplitude;
        waves_.push_back(w);
    }

    clamped_ = kaSum_ > 1e-6f && p.steepness * kaSum_ > kMaxSteepnessSum;
    steepness_ = (kaSum_ > 1e-6f && clamped_) ? kMaxSteepnessSum / kaSum_ : p.steepness;
    if (kaSum_ <= 1e-6f) steepness_ = p.steepness;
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
