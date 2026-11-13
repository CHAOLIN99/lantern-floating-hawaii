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
constexpr float kTurbulenceBase = 0.3f;
constexpr float kPeakAge = 0.5f;
constexpr uint32_t kRandomSalt = 0x7f4a7c15u;

using Clock = std::chrono::steady_clock;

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

void FireEmitter::sync(ParticleSystem& particles, const Params& params) {
    particles.setCapacity(std::clamp(params.fire.capacity, 0, kMaxCapacity));
}

void FireEmitter::emit(ParticleSystem& particles, int lantern, uint32_t lanternSeed, float flicker,
                       float spriteScale, const Params::Fire& p) {
    Particle* q = particles.emit();
    if (!q) return;
    const float s = p.flameSize;
    const glm::vec2 offset = diskPoint(random01(), random01()) * (p.wickRadius * s);
    const glm::vec2 side = diskPoint(random01(), random01()) * (p.sideSpeed * s);
    q->pos = glm::vec3(offset.x, shape::kCandleHeight, offset.y);
    q->vel = glm::vec3(side.x, (p.upSpeedMin + (p.upSpeedMax - p.upSpeedMin) * random01()) * s, side.y);
    q->life = p.lifeMin + (p.lifeMax - p.lifeMin) * random01();
    q->size0 = p.spriteSize * s * flicker * spriteScale * (0.8f + 0.4f * random01());
    q->size1 = q->size0 * p.growth;
    q->seed = sim::hashU32(counter_++);
    q->type = ParticleType::Fire;
    q->owner = lantern;
    q->ownerSeed = lanternSeed;
}

void FireEmitter::step(ParticleSystem& particles, const sim::LanternSim& lanterns, const LodManager& lod,
                       const Params& params, float t, float dt) {
    const Clock::time_point start = Clock::now();
    const Params::Fire& p = params.fire;
    const Params::Lod& lodP = params.lod;
    const std::vector<sim::Lantern>& ls = lanterns.lanterns();

    if (!p.enabled) {
        particles.clearType(ParticleType::Fire);
        state_.assign(ls.size(), LanternState{});
        stats_.burning = 0;
        stats_.maxReachSide = stats_.maxReachTop = 0.0f;
        stats_.stepMs = std::chrono::duration<float, std::milli>(Clock::now() - start).count();
        return;
    }

    state_.resize(ls.size());
    localUp_.resize(ls.size());
    for (size_t i = 0; i < ls.size(); ++i) {
        const sim::Lantern& l = ls[i];
        const glm::quat q = l.orientation * glm::angleAxis(l.yaw, glm::vec3(0.0f, 1.0f, 0.0f));
        localUp_[i] = glm::conjugate(q) * glm::vec3(0.0f, 1.0f, 0.0f);
    }

    stats_.burning = 0;
    for (size_t i = 0; i < ls.size(); ++i) {
        const sim::Lantern& l = ls[i];
        LanternState& st = state_[i];
        if (st.seed != l.seed) {
            st = LanternState{};
            st.seed = l.seed;
        }
        const float nearW = lod.nearWeight(static_cast<int>(i));
        const float midW = lod.midWeight(static_cast<int>(i));
        const float fireW = nearW + midW;
        if (fireW <= 1e-4f) {
            st.accumulator = 0.0f;
            continue;
        }
        ++stats_.burning;
        const float rate = (nearW * p.spawnRate + midW * lodP.midSpawnRate) * l.flicker.value * l.fade;
        const float spriteScale = 1.0f + midW * (lodP.midSpriteScale - 1.0f);
        st.accumulator += rate * dt;
        while (st.accumulator >= 1.0f) {
            st.accumulator -= 1.0f;
            emit(particles, static_cast<int>(i), l.seed, l.flicker.value, spriteScale, p);
        }
    }

    // Prefer a near-tier lantern for the flicker plot (highest near weight, then mid).
    stats_.nearestLantern = -1;
    float bestScore = -1.0f;
    for (size_t i = 0; i < ls.size(); ++i) {
        if (ls[i].fade < 1.0f) continue;
        const float score = lod.nearWeight(static_cast<int>(i)) * 2.0f + lod.midWeight(static_cast<int>(i));
        if (score > bestScore) {
            bestScore = score;
            stats_.nearestLantern = static_cast<int>(i);
        }
    }
    stats_.nearestDistance = 0.0f;

    const float s = p.flameSize;
    const float freq = p.turbulenceFrequency;
    const float rise = t * p.turbulenceSpeed;
    const float turbulence = p.turbulence * s / sim::FlowField::kCurlRms;
    const float halfWidth = innerHalfWidth();
    const float bottom = innerBottom();
    const float top = innerTop();
    const float topAgeY = bottom + p.topFraction * (top - bottom);
    // Fire sprites are bottom-anchored and grow upward by stretch*diameter, so the reach readout
    // uses that upward extent. Containment still uses a small core around the particle center.
    const float reachUp = std::max(p.stretch, 1.0f);
    const float reachSideScale = 0.5f;
    const float coreScale = std::clamp(p.containmentCore, 0.0f, 0.5f);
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
        if (ls[static_cast<size_t>(q.owner)].seed != q.ownerSeed) return false;
        const float d = diameter(q);
        const float core = coreScale * d;
        const float side = std::max(std::fabs(q.pos.x), std::fabs(q.pos.z)) + core;
        if (side > halfWidth || q.pos.y - core < bottom || q.pos.y + core > top) return false;
        const float sideR = reachSideScale * d;
        const float upR = reachUp * d;
        reachSide = std::max(reachSide, (std::max(std::fabs(q.pos.x), std::fabs(q.pos.z)) + sideR) / halfWidth);
        reachTop = std::max(reachTop, (q.pos.y + upR) / top);
        return true;
    };
    auto safeForces = [&](const Particle& q) {
        if (q.owner < 0 || static_cast<size_t>(q.owner) >= ls.size()) return ParticleForce{};
        return forces(q);
    };
    particles.update(dt, ParticleType::Fire, safeForces, keep);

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
