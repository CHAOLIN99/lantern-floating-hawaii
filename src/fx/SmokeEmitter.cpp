#include "fx/SmokeEmitter.h"

#include "sim/FlowField.h"
#include "sim/Hash.h"
#include "sim/LanternShape.h"
#include "sim/LanternSim.h"
#include "sim/Noise.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>

namespace fx {

namespace {

namespace shape = sim::lantern_shape;

constexpr float kTwoPi = 6.28318530718f;
constexpr float kSpawnFlickerBase = 1.3f; // rate multiplier = max(0, this − f)
constexpr uint32_t kRandomSalt = 0xA5C3F19Bu;

using Clock = std::chrono::steady_clock;

glm::vec2 diskPoint(float u, float v) {
    const float r = std::sqrt(u);
    const float a = kTwoPi * v;
    return {r * std::cos(a), r * std::sin(a)};
}

// Same transform as render::lanternModel (kept here so fx does not depend on render/).
glm::mat4 lanternModelLocal(const sim::Lantern& l) {
    const glm::mat4 T = glm::translate(glm::mat4(1.0f), l.pos);
    const glm::mat4 R = glm::mat4_cast(l.orientation * glm::angleAxis(l.yaw, glm::vec3(0.0f, 1.0f, 0.0f)));
    const glm::mat4 S = glm::scale(glm::mat4(1.0f), glm::vec3(l.size));
    return T * R * S;
}

// Top opening of the lantern in world space (center of the open top face).
glm::vec3 smokeSpawnWorld(const sim::Lantern& l) {
    const float y = shape::kFloatHeight + shape::kBodyHeight;
    return glm::vec3(lanternModelLocal(l) * glm::vec4(0.0f, y, 0.0f, 1.0f));
}

} // namespace

float SmokeEmitter::diameter(const Particle& p) {
    const float x = p.life > 0.0f ? std::clamp(p.age / p.life, 0.0f, 1.0f) : 1.0f;
    return p.size0 + (p.size1 - p.size0) * x;
}

float SmokeEmitter::alpha(const Particle& p) {
    const float x = p.life > 0.0f ? std::clamp(p.age / p.life, 0.0f, 1.0f) : 1.0f;
    // Fade in over the first 15 %, hold through mid-life, fade out over the last 40 %.
    const float fadeIn = std::clamp(x / 0.15f, 0.0f, 1.0f);
    const float fadeOut = 1.0f - std::clamp((x - 0.6f) / 0.4f, 0.0f, 1.0f);
    return fadeIn * fadeOut;
}

float SmokeEmitter::random01() { return sim::hash01(sim::hashU32(counter_++ ^ kRandomSalt)); }

void SmokeEmitter::emit(ParticleSystem& particles, const sim::Lantern& lantern, int index,
                        const Params::Smoke& p) {
    Particle* q = particles.emit();
    if (!q) return;
    const glm::vec3 origin = smokeSpawnWorld(lantern);
    const glm::vec2 offset = diskPoint(random01(), random01()) * (0.15f * lantern.size);
    q->pos = origin + glm::vec3(offset.x, 0.02f * lantern.size, offset.y);
    q->vel = glm::vec3((random01() - 0.5f) * 0.04f, p.riseSpeed * (0.7f + 0.6f * random01()),
                       (random01() - 0.5f) * 0.04f);
    q->life = p.lifeMin + (p.lifeMax - p.lifeMin) * random01();
    q->size0 = p.size0 * (0.85f + 0.3f * random01());
    q->size1 = p.size1 * (0.85f + 0.3f * random01());
    q->seed = sim::hashU32(counter_++);
    q->type = ParticleType::Smoke;
    q->owner = index;
    q->ownerSeed = lantern.seed;
}

void SmokeEmitter::step(ParticleSystem& particles, const sim::LanternSim& lanterns, const LodManager& lod,
                        const sim::FlowField& flow, const Params& params, float t, float dt) {
    const Clock::time_point start = Clock::now();
    const Params::Smoke& p = params.smoke;
    const std::vector<sim::Lantern>& ls = lanterns.lanterns();

    if (!p.enabled) {
        particles.clearType(ParticleType::Smoke);
        state_.assign(ls.size(), LanternState{});
        stats_ = SmokeStats{};
        stats_.stepMs = std::chrono::duration<float, std::milli>(Clock::now() - start).count();
        return;
    }

    state_.resize(ls.size());
    stats_.emitting = 0;
    for (size_t i = 0; i < ls.size(); ++i) {
        const sim::Lantern& l = ls[i];
        LanternState& st = state_[i];
        if (st.seed != l.seed) {
            st = LanternState{};
            st.seed = l.seed;
        }
        const float nearW = lod.nearWeight(static_cast<int>(i));
        if (nearW <= 1e-4f) {
            st.accumulator = 0.0f;
            continue;
        }
        ++stats_.emitting;
        const float flickerFactor = std::max(kSpawnFlickerBase - l.flicker.value, 0.0f);
        st.accumulator += p.spawnRate * flickerFactor * l.fade * nearW * dt;
        while (st.accumulator >= 1.0f) {
            st.accumulator -= 1.0f;
            emit(particles, l, static_cast<int>(i), p);
        }
    }

    const float turb = p.turbulence / sim::FlowField::kCurlRms;
    const float freq = p.turbulenceFrequency;
    const float rise = t * p.turbulenceSpeed;

    auto forces = [&](const Particle& q) {
        ParticleForce f;
        const glm::vec2 wind = flow.velocity(glm::vec2(q.pos.x, q.pos.z), t) * p.windStrength;
        const glm::vec3 targetVel(wind.x, p.riseSpeed, wind.y);
        // Relax toward (wind, rise): accel = (target − vel) * drag.
        f.accel = (targetVel - q.vel) * p.drag;
        const sim::NoiseSample n =
            sim::simplex3(glm::vec3(q.pos.x * freq, q.pos.z * freq, q.pos.y * freq - rise), q.seed);
        // Curl in XZ: (∂ψ/∂z, −∂ψ/∂x) mapped from noise XY.
        f.accel.x += turb * n.grad.y;
        f.accel.z += -turb * n.grad.x;
        f.accel.y += turb * 0.25f * n.grad.z;
        return f;
    };
    auto keep = [&](const Particle& q) {
        // Smoke is world-space and may outlive a respawn; drop it only if it falls far below the water.
        return q.pos.y > -2.0f;
    };
    particles.update(dt, ParticleType::Smoke, forces, keep);

    stats_.alive = 0;
    particles.forEach([&](const Particle& q) {
        if (q.type == ParticleType::Smoke) ++stats_.alive;
    });
    stats_.stepMs = std::chrono::duration<float, std::milli>(Clock::now() - start).count();
}

} // namespace fx
