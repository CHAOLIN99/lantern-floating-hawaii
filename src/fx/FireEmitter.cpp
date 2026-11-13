#include "fx/FireEmitter.h"

#include "sim/FlowField.h"
#include "sim/Hash.h"
#include "sim/LanternShape.h"
#include "sim/LanternSim.h"
#include "sim/Noise.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>

namespace fx {

namespace {

namespace shape = sim::lantern_shape;

constexpr float kTwoPi = 6.28318530718f;
constexpr int kMaxCapacity = 200000;
constexpr float kTurbulenceBase = 0.3f; // share of the turbulence at birth; it grows to 1 at the end of life
constexpr float kPeakAge = 0.5f;        // life fraction where a sprite reaches its peak size
constexpr uint32_t kRandomSalt = 0x7f4a7c15u;

using Clock = std::chrono::steady_clock;

// Uniform point in the unit disk.
glm::vec2 diskPoint(float u, float v) {
    const float r = std::sqrt(u);
    const float a = kTwoPi * v;
    return {r * std::cos(a), r * std::sin(a)};
}

} // namespace

float FireEmitter::innerHalfWidth() { return 0.5f * shape::kBodyWidth - shape::kBeamWidth; }
float FireEmitter::innerBottom() { return shape::kFloatHeight; }
float FireEmitter::innerTop() { return shape::kFloatHeight + shape::kBodyHeight; }

float FireEmitter::diameter(const Particle& p) {
    const float x = p.life > 0.0f ? std::clamp(p.age / p.life, 0.0f, 1.0f) : 1.0f;
    if (x < kPeakAge) return p.size0 + (p.size1 - p.size0) * (x / kPeakAge);
    return p.size1 * (1.0f - (x - kPeakAge) / (1.0f - kPeakAge));
}

float FireEmitter::random01() { return sim::hash01(sim::hashU32(counter_++ ^ kRandomSalt)); }

void FireEmitter::sync(ParticleSystem& particles, const sim::LanternSim& lanterns, const Params& params,
                       glm::vec3 cameraPos) {
    const Params::Fire& p = params.fire;
    particles.setCapacity(std::clamp(p.capacity, 0, kMaxCapacity));

    const std::vector<sim::Lantern>& ls = lanterns.lanterns();
    state_.resize(ls.size());
    order_.clear();
    for (size_t i = 0; i < ls.size(); ++i) {
        const glm::vec3 d = ls[i].pos - cameraPos;
        order_.emplace_back(glm::dot(d, d), static_cast<int>(i));
    }
    const size_t burn = std::min(order_.size(), static_cast<size_t>(std::max(p.maxLanterns, 0)));
    if (burn < order_.size()) {
        std::nth_element(order_.begin(), order_.begin() + static_cast<std::ptrdiff_t>(burn), order_.end());
    }
    for (LanternState& s : state_) s.selected = false;
    for (size_t k = 0; k < burn; ++k) state_[static_cast<size_t>(order_[k].second)].selected = true;

    // The nearest fully visible lantern, whose flicker the panel plots.
    stats_.nearestLantern = -1;
    float best = 0.0f;
    for (const auto& [d2, i] : order_) {
        if (ls[static_cast<size_t>(i)].fade < 1.0f) continue;
        if (stats_.nearestLantern < 0 || d2 < best) {
            best = d2;
            stats_.nearestLantern = i;
        }
    }
    stats_.nearestDistance = std::sqrt(best);
}

void FireEmitter::emit(ParticleSystem& particles, int lantern, uint32_t lanternSeed, float flicker,
                       const Params::Fire& p) {
    Particle* q = particles.emit();
    if (!q) return;
    const float s = p.flameSize;
    const glm::vec2 offset = diskPoint(random01(), random01()) * (p.wickRadius * s);
    const glm::vec2 side = diskPoint(random01(), random01()) * (p.sideSpeed * s);
    q->pos = glm::vec3(offset.x, shape::kCandleHeight, offset.y);
    q->vel = glm::vec3(side.x, (p.upSpeedMin + (p.upSpeedMax - p.upSpeedMin) * random01()) * s, side.y);
    q->life = p.lifeMin + (p.lifeMax - p.lifeMin) * random01();
    q->size0 = p.spriteSize * s * flicker * (0.8f + 0.4f * random01());
    q->size1 = q->size0 * p.growth;
    q->seed = sim::hashU32(counter_++);
    q->type = ParticleType::Fire;
    q->owner = lantern;
    q->ownerSeed = lanternSeed;
}

void FireEmitter::step(ParticleSystem& particles, const sim::LanternSim& lanterns, const Params& params, float t,
                       float dt) {
    const Clock::time_point start = Clock::now();
    const Params::Fire& p = params.fire;
    const std::vector<sim::Lantern>& ls = lanterns.lanterns();
    if (!p.enabled) {
        particles.clear();
        for (LanternState& s : state_) s = LanternState{};
        stats_.burning = 0;
        stats_.maxReachSide = stats_.maxReachTop = 0.0f;
        stats_.stepMs = 0.0f;
        return;
    }

    state_.resize(ls.size());
    localUp_.resize(ls.size());
    for (size_t i = 0; i < ls.size(); ++i) {
        const sim::Lantern& l = ls[i];
        const glm::quat q = l.orientation * glm::angleAxis(l.yaw, glm::vec3(0.0f, 1.0f, 0.0f));
        localUp_[i] = glm::conjugate(q) * glm::vec3(0.0f, 1.0f, 0.0f);
    }

    // Emit at the wicks first, so new particles get integrated and containment-checked before they are
    // drawn. The rate follows the flicker, the lantern's fade, and its selection weight.
    const float weightStep = dt / std::max(p.selectFade, 1e-3f);
    stats_.burning = 0;
    for (size_t i = 0; i < ls.size(); ++i) {
        const sim::Lantern& l = ls[i];
        LanternState& st = state_[i];
        if (st.seed != l.seed) {
            st = LanternState{};
            st.seed = l.seed;
            st.weight = 1.0f; // a respawned lantern fades in through its own fade instead
        }
        st.weight = st.selected ? std::min(st.weight + weightStep, 1.0f) : std::max(st.weight - weightStep, 0.0f);
        if (st.weight <= 0.0f) {
            st.accumulator = 0.0f;
            continue;
        }
        ++stats_.burning;
        const float f = l.flicker.value;
        st.accumulator += p.spawnRate * f * l.fade * st.weight * dt;
        while (st.accumulator >= 1.0f) {
            st.accumulator -= 1.0f;
            emit(particles, static_cast<int>(i), l.seed, f, p);
        }
    }

    // Move, age, and contain the live particles.
    const float s = p.flameSize;
    const float freq = p.turbulenceFrequency;
    const float rise = t * p.turbulenceSpeed;
    const float turbulence = p.turbulence * s / sim::FlowField::kCurlRms;
    const float halfWidth = innerHalfWidth();
    const float bottom = innerBottom();
    const float top = innerTop();
    const float topAgeY = bottom + p.topFraction * (top - bottom);
    const float reachScale = 0.5f * std::max(p.stretch, 1.0f); // sprite radius bound from its diameter
    float reachSide = 0.0f, reachTop = 0.0f;

    auto forces = [&](const Particle& q) {
        ParticleForce f;
        const auto owner = static_cast<size_t>(q.owner);
        const float lifeFrac = q.age / q.life;
        const sim::NoiseSample n =
            sim::simplex3(glm::vec3(q.pos.x * freq, q.pos.z * freq, q.pos.y * freq - rise), ls[owner].seed);
        const float grow = kTurbulenceBase + (1.0f - kTurbulenceBase) * lifeFrac;
        f.accel = localUp_[owner] * (p.buoyancy * s);
        f.accel.x += turbulence * grow * n.grad.y - p.centerPull * q.pos.x - p.sideDrag * q.vel.x;
        f.accel.z += -turbulence * grow * n.grad.x - p.centerPull * q.pos.z - p.sideDrag * q.vel.z;
        f.ageRate = q.pos.y > topAgeY ? p.topAgeRate : 1.0f;
        return f;
    };
    auto keep = [&](const Particle& q) {
        if (q.owner < 0 || static_cast<size_t>(q.owner) >= ls.size()) return false;
        if (ls[static_cast<size_t>(q.owner)].seed != q.ownerSeed) return false; // lantern was respawned
        const float r = reachScale * diameter(q);
        const float side = std::max(std::fabs(q.pos.x), std::fabs(q.pos.z)) + r;
        if (side > halfWidth || q.pos.y - r < bottom || q.pos.y + r > top) return false;
        reachSide = std::max(reachSide, side / halfWidth);
        reachTop = std::max(reachTop, (q.pos.y + r) / top);
        return true;
    };
    // Particles whose lantern disappeared (count lowered) must not reach the forces callback.
    auto safeForces = [&](const Particle& q) {
        if (q.owner < 0 || static_cast<size_t>(q.owner) >= ls.size()) return ParticleForce{};
        return forces(q);
    };
    particles.update(dt, safeForces, keep);

    stats_.maxReachSide = reachSide;
    stats_.maxReachTop = reachTop;
    if (stats_.nearestLantern >= 0 && static_cast<size_t>(stats_.nearestLantern) < ls.size()) {
        stats_.flickerHistory[stats_.historyOffset] = ls[static_cast<size_t>(stats_.nearestLantern)].flicker.value;
        stats_.historyOffset = (stats_.historyOffset + 1) % FireStats::kHistory;
        ++stats_.historyCount;
    }
    stats_.stepMs = std::chrono::duration<float, std::milli>(Clock::now() - start).count();
}

} // namespace fx
