#include "sim/LanternSim.h"

#include "sim/FlowField.h"
#include "sim/Hash.h"
#include "sim/LanternShape.h"
#include "sim/RippleSim.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>

namespace sim {

namespace {

namespace shape = lantern_shape;

constexpr float kTwoPi = 6.28318530718f;
constexpr int kSpawnTries = 24;
constexpr int kDepthTries = 32;            // rejection-sampling tries for a respawn depth
constexpr float kMaxExponent = 30.0f;      // keeps exp() finite when the drift is nearly 0
constexpr float kSpawnClearance = 1.25f;   // a new lantern needs this multiple of the contact distance free
constexpr uint32_t kWanderSalt = 0x9e3779b9u;

constexpr int kSpacingSamplesPerHistory = 10; // spacing measurements per plotted history sample (1 s)

using Clock = std::chrono::steady_clock;

// Right-hand side of the drift direction (+X when drifting toward -Z).
glm::vec2 lateralDirection(glm::vec2 dir) { return {-dir.y, dir.x}; }

float collisionRadius(const Lantern& l, const Params::LanternPhysics& phys) { return phys.collisionRadius * l.size; }

float draftOf(const Lantern& l, const Params::LanternPhysics& phys) {
    return phys.draft * shape::kFloatHeight * l.size;
}

// Distance ahead of the camera with density ~ d^-falloff on [near, far] (inverse CDF).
float sampleDistance(float u, float nearD, float farD, float falloff) {
    const float e = 1.0f - falloff;
    if (std::fabs(e) < 1e-3f) return nearD * std::pow(farD / nearD, u);
    const float a = std::pow(nearD, e);
    const float b = std::pow(farD, e);
    return std::pow(a + u * (b - a), 1.0f / e);
}

// Integral of d^-q over [a, b].
float powerIntegral(float q, float a, float b) {
    if (b <= a) return 0.0f;
    const float e = 1.0f - q;
    if (std::fabs(e) < 1e-3f) return std::log(b / a);
    return (std::pow(b, e) - std::pow(a, e)) / e;
}

// Where respawned lanterns go so that, with the current carrying lanterns away at speed v (the
// uniform part of the flow along the strip; the swirl averages out) and a mean life tau, the
// density along the strip stays near the target rho(d) ~ d^-p. In steady state
// v rho' = S - rho / tau, so the source is S = rho (1/tau - v p / d). Below d* = v p tau that is
// negative: lanterns there drift out faster than the target can be kept without removing any.
// Instead, an inflow enters from a zone just in front of the camera (mostly below the view) and
// thins out by deaths as it drifts, rho(d) = rho(d*) exp((d* - d) / (v tau)); it is sized so that
// it meets the target at d*. Beyond d* the deep source keeps the falloff. Inside the entry zone,
// where respawns land uniformly, the density builds up linearly to rho(near) at its far edge.
struct RespawnPlan {
    float entryShare;  // share of the steady-state count inside the entry zone (initial placement)
    float nearChance;  // share on [near, d*] (initial placement)
    float entryChance; // probability that a respawn goes to the entry zone
    float dStar;       // no deep spawns closer than this
    float vpTau;       // acceptance for a deep spawn at d is 1 - vpTau / d
    float decay;       // v tau: decay length of the inflow, m
};

RespawnPlan planRespawns(const Params& params, float speedAlong, float nearD, float farD) {
    const Params::Lanterns& lp = params.lanterns;
    const float p = lp.spawnFalloff;
    const float v = std::max(speedAlong, 0.0f);
    const float tau = std::max(lp.meanLife, 1.0f);
    RespawnPlan plan{};
    plan.vpTau = v * p * tau;
    plan.dStar = std::clamp(plan.vpTau, nearD, farD);
    plan.decay = std::max(v * tau, 1e-3f);
    // Rates up to the common factor N / integral(rho).
    const float rhoStar = std::pow(plan.dStar, -p);
    const float entryMid = std::max(nearD - 0.5f * lp.entryDepth, 0.0f);
    const float entry = v * rhoStar * std::exp(std::min((plan.dStar - entryMid) / plan.decay, kMaxExponent));
    const float deep = powerIntegral(p, plan.dStar, farD) / tau - v * p * powerIntegral(p + 1.0f, plan.dStar, farD);
    plan.entryChance = v > 0.0f ? entry / std::max(entry + std::max(deep, 0.0f), 1e-9f) : 0.0f;
    const float rhoNear = rhoStar * std::exp((plan.dStar - nearD) / plan.decay);
    const float nearPart = rhoStar * plan.decay * (std::exp((plan.dStar - nearD) / plan.decay) - 1.0f);
    const float entryPart = v > 0.0f ? 0.5f * std::min(lp.entryDepth, nearD) * rhoNear : 0.0f;
    const float total = std::max(entryPart + nearPart + powerIntegral(p, plan.dStar, farD), 1e-9f);
    plan.entryShare = entryPart / total;
    plan.nearChance = nearPart / total;
    return plan;
}

// Target tilt as a rotation vector that turns +Y onto the surface normal, scaled down for big
// floats and limited.
glm::vec2 tiltTarget(glm::vec3 n, float size, const Params::LanternPhysics& phys) {
    const glm::vec2 nh(n.x, n.z);
    const float len = glm::length(nh);
    if (len < 1e-7f) return glm::vec2(0.0f);
    const float sizeScale = std::min(phys.tiltRefSize / size, 1.0f);
    const float angle = std::min(std::atan2(len, n.y) * sizeScale, glm::radians(phys.tiltLimitDeg));
    return angle * glm::vec2(n.z, -n.x) / len;
}

glm::quat tiltQuat(glm::vec2 r) {
    const float angle = glm::length(r);
    if (angle < 1e-7f) return {1.0f, 0.0f, 0.0f, 0.0f};
    return glm::angleAxis(angle, glm::vec3(r.x, 0.0f, r.y) / angle);
}

// Slow per-lantern velocity on top of the current, from two seeded sines.
glm::vec2 wander(uint32_t seed, float t, const Params::LanternPhysics& phys) {
    const float w = kTwoPi * phys.wanderFrequency;
    const float fx = 0.7f + 0.6f * hash01(seed ^ kWanderSalt);
    const float fz = 0.7f + 0.6f * hash01(seed ^ (kWanderSalt * 2u));
    const float px = kTwoPi * hash01(seed ^ (kWanderSalt * 3u));
    const float pz = kTwoPi * hash01(seed ^ (kWanderSalt * 4u));
    return phys.wanderSpeed * glm::vec2(std::sin(w * fx * t + px), std::sin(w * fz * t + pz));
}

} // namespace

glm::mat4 lanternModel(const Lantern& l) {
    glm::mat4 model = glm::translate(glm::mat4(1.0f), l.pos) * glm::mat4_cast(l.orientation);
    model = glm::rotate(model, l.yaw, glm::vec3(0.0f, 1.0f, 0.0f));
    return glm::scale(model, glm::vec3(l.size));
}

void LanternSim::sync(const Params& params, const WaveModel& waves, const FlowField& flow,
                      const RippleHeights& ripples, float t, glm::vec2 anchorXZ) {
    anchor_ = anchorXZ;
    bool initialFill = false;
    if (respawnAll_ || !initialized_) {
        lanterns_.clear();
        rng_.seed(params.lanterns.seed);
        stats_ = LanternStats{};
        respawnAll_ = false;
        initialized_ = true;
        initialFill = true;
    }

    const size_t want = static_cast<size_t>(std::clamp(params.lanterns.count, 0, kMaxCount));
    if (lanterns_.size() != want) resetSpacingBaseline();
    if (lanterns_.size() > want) lanterns_.resize(want);
    if (lanterns_.size() < want) {
        const WaveModel::Phases ph = waves.phasesAt(t);
        lanterns_.reserve(want);
        while (lanterns_.size() < want) {
            lanterns_.emplace_back();
            spawn(lanterns_.size() - 1, params, waves, flow, ripples, ph, t, initialFill);
        }
    }
    stats_.count = static_cast<int>(lanterns_.size());
    if (!stats_.spacingValid) measureSpacing(flow.driftDirection(), t);
}

void LanternSim::resetSpacingBaseline() {
    stats_.spacingValid = false;
    stats_.spacingHistoryCount = 0;
    stats_.spacingHistoryOffset = 0;
    stepsSinceSpacing_ = 0;
    spacingSamples_ = 0;
}

LanternSim::SurfaceFit LanternSim::fitSurface(const Lantern& l, const WaveModel& waves,
                                              const WaveModel::Phases& ph,
                                              const RippleHeights& ripples) const {
    // The float's local axes after the yaw rotation about +Y.
    const glm::vec2 ex(std::cos(l.yaw), -std::sin(l.yaw));
    const glm::vec2 ez(std::sin(l.yaw), std::cos(l.yaw));
    const float half = 0.5f * shape::kFloatWidth * l.size;
    const glm::vec2 c(l.pos.x, l.pos.z);

    float h[2][2];
    for (int a = 0; a < 2; ++a) {
        for (int b = 0; b < 2; ++b) {
            const float sx = a ? half : -half;
            const float sz = b ? half : -half;
            const glm::vec2 xz = c + ex * sx + ez * sz;
            // Wave + one-frame-late ripple; RippleHeights::height is 0 when the copy is off.
            h[a][b] = waves.height(xz, ph) + ripples.height(xz);
        }
    }
    // Least-squares plane through 4 symmetric corners: the slopes are the edge-averaged differences.
    const float gx = ((h[1][0] + h[1][1]) - (h[0][0] + h[0][1])) / (4.0f * half);
    const float gz = ((h[0][1] + h[1][1]) - (h[0][0] + h[1][0])) / (4.0f * half);
    const glm::vec2 grad = ex * gx + ez * gz;

    SurfaceFit fit{};
    fit.height = 0.25f * (h[0][0] + h[0][1] + h[1][0] + h[1][1]);
    fit.normal = glm::normalize(glm::vec3(-grad.x, 1.0f, -grad.y));
    return fit;
}

bool LanternSim::isFree(glm::vec2 xz, float radius, size_t self, float radiusScale) const {
    for (size_t j = 0; j < lanterns_.size(); ++j) {
        if (j == self) continue;
        const Lantern& o = lanterns_[j];
        const float minDist = kSpawnClearance * (radius + radiusScale * o.size);
        const glm::vec2 d = glm::vec2(o.pos.x, o.pos.z) - xz;
        if (glm::dot(d, d) < minDist * minDist) return false;
    }
    return true;
}

void LanternSim::spawn(size_t i, const Params& params, const WaveModel& waves, const FlowField& flow,
                       const RippleHeights& ripples, const WaveModel::Phases& ph, float t, bool initial) {
    const Params::Lanterns& lp = params.lanterns;
    const Params::LanternPhysics& phys = params.lanternPhysics;
    std::uniform_real_distribution<float> u01(0.0f, 1.0f);
    const glm::vec2 dir = flow.driftDirection();
    const glm::vec2 right = lateralDirection(dir);
    const float farD = std::max(lp.stripLength, lp.spawnNear + 1.0f);
    const float nearD = std::clamp(lp.spawnNear, 0.1f, farD - 0.5f);
    const float minSize = std::max(lp.minSize, 0.05f);
    const float maxSize = std::max(lp.maxSize, minSize);

    // The first lanterns follow the steady-state density directly; respawns follow the source that keeps it.
    const RespawnPlan plan = planRespawns(params, glm::dot(flow.uniformVelocity(), dir), nearD, farD);
    const float entryStart = std::max(nearD - lp.entryDepth, 0.0f);
    const float keepDepth = lanterns_[i].respawnDepth;
    auto sampleDepth = [&]() {
        if (keepDepth >= 0.0f) return std::clamp(keepDepth, entryStart, farD);
        if (initial) {
            const float u = u01(rng_);
            if (u < plan.entryShare) { // density rising linearly across the entry zone
                return entryStart + (nearD - entryStart) * std::sqrt(u01(rng_));
            }
            if (u < plan.entryShare + plan.nearChance) { // inverse CDF of exp((d* - d) / decay) on [near, d*]
                const float e = std::exp((plan.dStar - nearD) / plan.decay);
                return plan.dStar - plan.decay * std::log(e - u01(rng_) * (e - 1.0f));
            }
            return sampleDistance(u01(rng_), plan.dStar, farD, lp.spawnFalloff);
        }
        if (u01(rng_) < plan.entryChance) return entryStart + (nearD - entryStart) * u01(rng_);
        float d = farD;
        for (int k = 0; k < kDepthTries; ++k) {
            d = sampleDistance(u01(rng_), plan.dStar, farD, lp.spawnFalloff);
            if (u01(rng_) < 1.0f - plan.vpTau / d) break;
        }
        return d;
    };

    Lantern& l = lanterns_[i];
    // Rejection sampling against the other lanterns; after the last try the collisions sort it out.
    glm::vec2 xz(0.0f);
    float size = minSize;
    for (int attempt = 0; attempt < kSpawnTries; ++attempt) {
        const float d = sampleDepth();
        // Closer than d* the lanterns come from the entry zone, and the divergence-free current
        // can't widen that stream into a wedge, so the whole inflow region (initial placement and
        // entry respawns) shares the wedge width at its middle. Deeper, the wedge itself.
        const float wedgeD = d < plan.dStar ? 0.5f * (nearD + plan.dStar) : d;
        const float halfW = std::min(lp.spawnWedgeHalfWidth + lp.spawnWedgeSlope * wedgeD, 0.5f * lp.stripWidth);
        xz = anchor_ + dir * d + right * (halfW * (2.0f * u01(rng_) - 1.0f));
        size = (minSize + (maxSize - minSize) * u01(rng_)) * (1.0f + (lp.farSizeScale - 1.0f) * d / farD);
        if (isFree(xz, phys.collisionRadius * size, i, phys.collisionRadius)) break;
    }

    l = Lantern{};
    l.seed = static_cast<uint32_t>(rng_());
    l.size = size;
    l.yaw = kTwoPi * u01(rng_);
    const float minLife = std::max(lp.minLife, 0.0f);
    l.life = minLife - std::max(lp.meanLife - minLife, 0.0f) * std::log(1.0f - u01(rng_));
    l.pos = glm::vec3(xz.x, 0.0f, xz.y);
    // Start moving with the water (and spinning with it) so a new lantern does not lurch.
    const FlowSample fs = flow.sample(xz, t);
    l.velXZ = fs.velocity;
    l.yawRate = phys.yawSpin * fs.vorticity;

    // Start at rest on the surface so a new lantern does not bounce.
    const SurfaceFit fit = fitSurface(l, waves, ph, ripples);
    l.targetY = fit.height - draftOf(l, phys);
    l.pos.y = l.targetY;
    l.tilt = tiltTarget(fit.normal, l.size, phys);
    l.targetTilt = l.tilt;
    l.orientation = tiltQuat(l.tilt);
    Flicker::reset(l.flicker, l.seed, t, params.flicker);
}

LanternSim::StripExit LanternSim::stripExit(const Lantern& l, const Params& params, glm::vec2 dir) const {
    const Params::Lanterns& lp = params.lanterns;
    const glm::vec2 rel = glm::vec2(l.pos.x, l.pos.z) - anchor_;
    const float along = glm::dot(rel, dir);
    if (along > lp.stripLength || along < -lp.stripBack) return StripExit::End;
    if (std::fabs(glm::dot(rel, lateralDirection(dir))) > 0.5f * lp.stripWidth) return StripExit::Side;
    return StripExit::None;
}

void LanternSim::rebuildHash(float cellSize) {
    points_.resize(lanterns_.size());
    for (size_t i = 0; i < lanterns_.size(); ++i) points_[i] = glm::vec2(lanterns_[i].pos.x, lanterns_[i].pos.z);
    hash_.build(points_.data(), points_.size(), cellSize);
}

// Pairwise soft contacts: each lantern of an overlapping pair moves back by half the overlap, and
// the approaching part of the relative velocity is cancelled (equal masses, restitution e).
void LanternSim::resolveCollisions(const Params::LanternPhysics& phys, float cellSize) {
    const float e = std::clamp(phys.restitution, 0.0f, 1.0f);
    for (int iter = 0; iter < std::max(phys.collisionIterations, 1); ++iter) {
        rebuildHash(cellSize);
        for (size_t i = 0; i < lanterns_.size(); ++i) {
            Lantern& a = lanterns_[i];
            const float ra = collisionRadius(a, phys);
            hash_.forEachNear(points_[i], [&](uint32_t j) {
                if (j <= i) return;
                Lantern& b = lanterns_[j];
                const float rsum = ra + collisionRadius(b, phys);
                glm::vec2 d(b.pos.x - a.pos.x, b.pos.z - a.pos.z);
                const float dist2 = glm::dot(d, d);
                if (dist2 >= rsum * rsum) return;
                if (iter == 0) ++stats_.contactsEver;
                const float dist = std::sqrt(dist2);
                glm::vec2 n;
                if (dist > 1e-6f) {
                    n = d / dist;
                } else {
                    const float angle = kTwoPi * hash01(a.seed ^ b.seed);
                    n = glm::vec2(std::cos(angle), std::sin(angle));
                }
                const glm::vec2 push = n * (0.5f * (rsum - dist));
                a.pos.x -= push.x;
                a.pos.z -= push.y;
                b.pos.x += push.x;
                b.pos.z += push.y;
                const float vn = glm::dot(b.velXZ - a.velXZ, n);
                if (vn < 0.0f) {
                    const glm::vec2 impulse = n * (0.5f * (1.0f + e) * vn);
                    a.velXZ += impulse;
                    b.velXZ -= impulse;
                }
            });
        }
    }
}

void LanternSim::step(const Params& params, const WaveModel& waves, const FlowField& flow,
                      const RippleHeights& ripples, float t, float dt) {
    const Clock::time_point start = Clock::now();
    const Params::LanternPhysics& phys = params.lanternPhysics;
    const WaveModel::Phases ph = waves.phasesAt(t);

    const float k = phys.buoyancyK;
    const float c = 2.0f * std::sqrt(std::max(k, 0.0f)) * phys.buoyancyDamping;
    const float kt = phys.tiltK;
    const float ct = 2.0f * std::sqrt(std::max(kt, 0.0f)) * phys.tiltDamping;
    const float tiltLimit = glm::radians(phys.tiltLimitDeg);
    const float fadeStep = dt / std::max(params.lanterns.fadeTime, 1e-3f);
    const float dragStep = std::min(phys.drag * dt, 1.0f);
    const float yawStep = std::min(phys.yawDamping * dt, 1.0f);

    for (Lantern& l : lanterns_) {
        l.age += dt;
        l.fade = l.recycling ? std::max(l.fade - fadeStep, 0.0f) : std::min(l.fade + fadeStep, 1.0f);

        // 0. Candle flicker (drives the fire and the paper glow).
        const uint32_t gustsBefore = l.flicker.gustCount;
        Flicker::update(l.flicker, l.seed, t, dt, params.flicker);
        stats_.gustsEver += l.flicker.gustCount - gustsBefore;

        const SurfaceFit fit = fitSurface(l, waves, ph, ripples);

        // 1. Buoyancy: spring-damper toward the mean corner height minus the draft (semi-implicit Euler).
        // The damper acts on the velocity relative to the surface, like water drag, so the float
        // does not trail the swell.
        const float targetY = fit.height - draftOf(l, phys);
        const float targetVelY = (targetY - l.targetY) / dt;
        l.targetY = targetY;
        l.velY += (k * (targetY - l.pos.y) + c * (targetVelY - l.velY)) * dt;
        l.pos.y += l.velY * dt;

        // 2. Tilt: spring-damper on the tilt rotation vector toward the fitted plane's normal (again
        // damped relative to the surface's own tilt rate), limited.
        const glm::vec2 tiltGoal = tiltTarget(fit.normal, l.size, phys);
        const glm::vec2 tiltGoalRate = (tiltGoal - l.targetTilt) / dt;
        l.targetTilt = tiltGoal;
        glm::vec2 w(l.angVel.x, l.angVel.z);
        w += (kt * (tiltGoal - l.tilt) + ct * (tiltGoalRate - w)) * dt;
        l.tilt += w * dt;
        const float angle = glm::length(l.tilt);
        if (angle > tiltLimit) {
            const glm::vec2 axis = l.tilt / angle;
            l.tilt = axis * tiltLimit;
            const float outward = glm::dot(w, axis);
            if (outward > 0.0f) w -= axis * outward;
        }
        l.angVel = glm::vec3(w.x, 0.0f, w.y);
        l.orientation = tiltQuat(l.tilt);

        // 3. Drift: relax toward the local current plus a little per-lantern wander.
        const FlowSample fs = flow.sample(glm::vec2(l.pos.x, l.pos.z), t);
        l.velXZ += (fs.velocity + wander(l.seed, t, phys) - l.velXZ) * dragStep;
        l.pos.x += l.velXZ.x * dt;
        l.pos.z += l.velXZ.y * dt;

        // 4. Yaw: the spin relaxes toward the water's local rotation rate.
        l.yawRate += (phys.yawSpin * fs.vorticity - l.yawRate) * yawStep;
        l.yaw = std::fmod(l.yaw + l.yawRate * dt, kTwoPi);
    }

    // 5. Collisions. The cell must cover the largest contact distance. Sizes are fixed at spawn, so
    // use the live lanterns (the size params may have changed since, and farSizeScale can exceed 1).
    float largest = 0.0f;
    for (const Lantern& l : lanterns_) largest = std::max(largest, l.size);
    const float cellSize = std::max(1.0f, 2.0f * phys.collisionRadius * largest);
    if (phys.collisions) resolveCollisions(phys, cellSize);

    // 6. Recycling: fade out past the strip or at the end of life, then respawn and fade in.
    // Lanterns that the swirl carries out over a side edge come back at the same distance ahead,
    // so the side edges don't drain the far water (the respawn plan only models the ends).
    const glm::vec2 dir = flow.driftDirection();
    for (size_t i = 0; i < lanterns_.size(); ++i) {
        Lantern& l = lanterns_[i];
        if (!l.recycling) {
            const StripExit exit = stripExit(l, params, dir);
            if (exit == StripExit::Side) {
                l.respawnDepth = std::max(glm::dot(glm::vec2(l.pos.x, l.pos.z) - anchor_, dir), 0.0f);
            }
            l.recycling = exit != StripExit::None || l.age >= l.life;
        }
        if (l.recycling && l.fade <= 0.0f) {
            spawn(i, params, waves, flow, ripples, ph, t, false);
            ++stats_.respawns;
        }
    }

    measure(params, flow, cellSize);
    measureFlicker(params.flicker, t);
    if (++stepsSinceSpacing_ >= LanternStats::kSpacingInterval) measureSpacing(dir, t);
    stats_.stepMs = std::chrono::duration<float, std::milli>(Clock::now() - start).count();
}

void LanternSim::measureFlicker(const Params::Flicker& p, float t) {
    LanternStats& s = stats_;
    s.gustsActive = 0;
    if (lanterns_.empty()) {
        s.flickerMean = s.flickerMin = s.flickerMax = 0.0f;
        return;
    }
    float sum = 0.0f;
    s.flickerMin = Flicker::kMax;
    s.flickerMax = Flicker::kMin;
    for (const Lantern& l : lanterns_) {
        sum += l.flicker.value;
        s.flickerMin = std::min(s.flickerMin, l.flicker.value);
        s.flickerMax = std::max(s.flickerMax, l.flicker.value);
        if (Flicker::inGust(l.flicker, t, p)) ++s.gustsActive;
    }
    s.flickerMean = sum / static_cast<float>(lanterns_.size());
}

// Mean nearest-neighbour distance, brute force over all pairs (a few hundred lanterns, every 0.1 s).
void LanternSim::measureSpacing(glm::vec2 dir, float t) {
    stepsSinceSpacing_ = 0;
    LanternStats& s = stats_;
    const size_t n = lanterns_.size();
    if (n < 2) return;
    double sumAll = 0.0, sumNear = 0.0;
    int nearCount = 0;
    for (size_t i = 0; i < n; ++i) {
        const glm::vec2 p(lanterns_[i].pos.x, lanterns_[i].pos.z);
        float best = std::numeric_limits<float>::max();
        for (size_t j = 0; j < n; ++j) {
            if (j == i) continue;
            const glm::vec2 d = glm::vec2(lanterns_[j].pos.x, lanterns_[j].pos.z) - p;
            best = std::min(best, glm::dot(d, d));
        }
        const float nn = std::sqrt(best);
        sumAll += nn;
        if (glm::dot(p - anchor_, dir) < LanternStats::kBandEdges[1]) {
            sumNear += nn;
            ++nearCount;
        }
    }
    s.nnMean = static_cast<float>(sumAll / static_cast<double>(n));
    s.nnMeanNear = nearCount > 0 ? static_cast<float>(sumNear / nearCount) : 0.0f;

    if (!s.spacingValid) {
        s.spacingValid = true;
        s.nnStart = s.nnMean;
        s.nnStartNear = s.nnMeanNear;
        s.nnStartTime = t;
        s.nnRatioMin = s.nnRatioMax = 1.0f;
        s.nnNearRatioMin = s.nnNearRatioMax = 1.0f;
    }
    const float ratio = s.nnStart > 0.0f ? s.nnMean / s.nnStart : 1.0f;
    const float nearRatio = s.nnStartNear > 0.0f ? s.nnMeanNear / s.nnStartNear : 1.0f;
    s.nnRatioMin = std::min(s.nnRatioMin, ratio);
    s.nnRatioMax = std::max(s.nnRatioMax, ratio);
    s.nnNearRatioMin = std::min(s.nnNearRatioMin, nearRatio);
    s.nnNearRatioMax = std::max(s.nnNearRatioMax, nearRatio);
    if (spacingSamples_++ % kSpacingSamplesPerHistory == 0) {
        s.spacingHistory[s.spacingHistoryOffset] = ratio;
        s.spacingHistoryOffset = (s.spacingHistoryOffset + 1) % LanternStats::kSpacingHistory;
        ++s.spacingHistoryCount;
    }
}

void LanternSim::measure(const Params& params, const FlowField& flow, float cellSize) {
    const Params::LanternPhysics& phys = params.lanternPhysics;
    const glm::vec2 dir = flow.driftDirection();
    const glm::vec2 uniform = flow.uniformVelocity();
    LanternStats& s = stats_;
    s.count = static_cast<int>(lanterns_.size());
    s.fadingIn = 0;
    s.recycling = 0;
    s.overlapPairs = 0;
    s.maxOverlap = 0.0f;
    s.maxTiltDeg = 0.0f;
    s.bands[0] = s.bands[1] = s.bands[2] = 0;
    s.maxYawRateDeg = 0.0f;
    float drift = 0.0f, tilt = 0.0f, velY2 = 0.0f, gap = 0.0f, swirl2 = 0.0f, yawRate = 0.0f;

    rebuildHash(cellSize);
    overlapping_.assign(lanterns_.size(), 0);
    for (size_t i = 0; i < lanterns_.size(); ++i) {
        const Lantern& l = lanterns_[i];
        if (l.recycling) {
            ++s.recycling;
        } else if (l.fade < 1.0f) {
            ++s.fadingIn;
        }
        const float along = glm::dot(glm::vec2(l.pos.x, l.pos.z) - anchor_, dir);
        ++s.bands[along < LanternStats::kBandEdges[0] ? 0 : (along < LanternStats::kBandEdges[1] ? 1 : 2)];
        drift += glm::dot(l.velXZ, dir);
        const float tiltDeg = glm::degrees(glm::length(l.tilt));
        tilt += tiltDeg;
        s.maxTiltDeg = std::max(s.maxTiltDeg, tiltDeg);
        velY2 += l.velY * l.velY;
        gap += std::fabs(l.pos.y - l.targetY);
        const glm::vec2 dv = l.velXZ - uniform;
        swirl2 += glm::dot(dv, dv);
        const float yawDeg = glm::degrees(std::fabs(l.yawRate));
        yawRate += yawDeg;
        s.maxYawRateDeg = std::max(s.maxYawRateDeg, yawDeg);

        const float ra = collisionRadius(l, phys);
        hash_.forEachNear(points_[i], [&](uint32_t j) {
            if (j <= i) return;
            const float overlap = ra + collisionRadius(lanterns_[j], phys) - glm::distance(points_[i], points_[j]);
            if (overlap <= LanternStats::kOverlapTolerance) return;
            ++s.overlapPairs;
            s.maxOverlap = std::max(s.maxOverlap, overlap);
            overlapping_[i] = overlapping_[j] = 1;
        });
    }
    s.maxOverlapEver = std::max(s.maxOverlapEver, s.maxOverlap);
    if (s.overlapPairs > 0) ++s.overlapStepsEver;

    const float n = std::max(static_cast<float>(lanterns_.size()), 1.0f);
    s.meanDriftAlong = drift / n;
    s.meanTiltDeg = tilt / n;
    s.rmsVelY = std::sqrt(velY2 / n);
    s.meanSurfaceGap = gap / n;
    s.swirlRms = std::sqrt(swirl2 / n);
    s.meanYawRateDeg = yawRate / n;
}

} // namespace sim
