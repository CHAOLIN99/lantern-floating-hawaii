#pragma once

#include "Params.h"
#include "sim/Flicker.h"
#include "sim/SpatialHash.h"
#include "sim/WaveModel.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdint>
#include <random>
#include <vector>

namespace sim {

class RippleHeights;

struct Lantern {
    glm::vec3 pos{0.0f};    // world position of the float's bottom center, m
    glm::vec2 velXZ{0.0f};  // m/s
    float velY = 0.0f;      // m/s
    glm::quat orientation{1.0f, 0.0f, 0.0f, 0.0f}; // tilt away from the vertical; yaw is applied before it
    glm::vec3 angVel{0.0f}; // tilt angular velocity (horizontal axis), rad/s
    glm::vec2 tilt{0.0f};   // tilt as a rotation vector: XZ of axis * angle, rad
    float yaw = 0.0f;       // rad about +Y
    float yawRate = 0.0f;   // rad/s, driven by the flow's vorticity
    float size = 0.35f;     // paper body edge, m
    float targetY = 0.0f;   // buoyancy target of the last step (mean corner height minus draft)
    glm::vec2 targetTilt{0.0f}; // tilt target of the last step
    uint32_t seed = 0;      // per-lantern random values (tint, glow, wander) derive from it
    float age = 0.0f;       // s
    float life = 0.0f;      // s
    float fade = 0.0f;      // 0..1 presence: ramps up after a spawn and down before a recycle
    bool recycling = false; // fading out; respawned once fade reaches 0
    float respawnDepth = -1.0f; // >= 0: left the strip over a side edge, respawn this far ahead (m)
    FlickerState flicker;   // candle flicker
};

// Unit lantern -> world: translation * tilt * yaw * uniform scale by the lantern size.
glm::mat4 lanternModel(const Lantern& l);

struct LanternStats {
    static constexpr float kOverlapTolerance = 0.001f; // m; shallower contacts count as touching

    int count = 0;
    int fadingIn = 0;
    int recycling = 0;
    long long respawns = 0;
    int overlapPairs = 0;         // pairs overlapping by more than the tolerance after the last step
    float maxOverlap = 0.0f;      // deepest overlap after the last step, m
    float maxOverlapEver = 0.0f;  // since the last respawn-all, m
    long long overlapStepsEver = 0; // steps that ended with at least one overlapping pair
    long long contactsEver = 0;     // pair-steps in contact (pushed apart) since the last respawn-all
    float meanDriftAlong = 0.0f;  // mean velocity along the current's direction, m/s
    float meanTiltDeg = 0.0f;
    float maxTiltDeg = 0.0f;
    float rmsVelY = 0.0f;         // m/s
    float meanSurfaceGap = 0.0f;  // mean |y - buoyancy target|, m
    float stepMs = 0.0f;          // CPU time of the last step
    // Lanterns by distance ahead of the camera along the current: < 20 m, 20-80 m, > 80 m.
    static constexpr float kBandEdges[2] = {20.0f, 80.0f};
    int bands[3] = {0, 0, 0};

    // Flow response.
    float swirlRms = 0.0f;       // rms of |lantern velocity - uniform current (drift + Stokes)|, m/s
    float meanYawRateDeg = 0.0f; // mean |yaw rate|, deg/s
    float maxYawRateDeg = 0.0f;

    // Flicker after the last step, over all lanterns.
    float flickerMean = 0.0f, flickerMin = 0.0f, flickerMax = 0.0f;
    int gustsActive = 0;          // lanterns inside a gust right now
    long long gustsEver = 0;      // gusts started since the last respawn-all

    // Spacing, measured every kSpacingInterval steps: the mean distance from
    // each lantern to its nearest neighbour, over all lanterns and over those < kBandEdges[1] ahead
    // ("near"). The baseline is the first measurement after a respawn-all or a count change; the
    // ratios to it are tracked as min/max since then.
    static constexpr int kSpacingInterval = 12; // steps (0.1 s)
    static constexpr int kSpacingHistory = 180; // 1 s samples of the all-lantern ratio for the plot
    bool spacingValid = false;
    float nnMean = 0.0f, nnMeanNear = 0.0f;   // m
    float nnStart = 0.0f, nnStartNear = 0.0f; // baseline, m
    float nnStartTime = 0.0f;                 // sim time of the baseline, s
    float nnRatioMin = 1.0f, nnRatioMax = 1.0f;
    float nnNearRatioMin = 1.0f, nnNearRatioMax = 1.0f;
    float spacingHistory[kSpacingHistory] = {};
    int spacingHistoryCount = 0;  // samples written so far (the ring holds the last kSpacingHistory)
    int spacingHistoryOffset = 0; // next write position
};

class FlowField;

// Lantern dynamics: buoyancy and tilt from the waves (spring-dampers), drift with the
// current (flow field), yaw spin from the flow's vorticity, soft collisions through a spatial
// hash, and recycling inside a play strip that follows the camera.
class LanternSim {
public:
    static constexpr int kMaxCount = 2000; // lantern count cap (UI and --lanterns)

    // Matches the lantern count to the params (spawning or dropping lanterns) and carries out a
    // requested respawn. Call once per frame before the fixed steps; `anchorXZ` is the camera XZ.
    void sync(const Params& params, const WaveModel& waves, const FlowField& flow, const RippleHeights& ripples,
              float t, glm::vec2 anchorXZ);
    void requestRespawnAll() { respawnAll_ = true; }
    // One fixed step ending at time `t`. `ripples` is the one-frame-late CPU copy (empty when off).
    void step(const Params& params, const WaveModel& waves, const FlowField& flow, const RippleHeights& ripples,
              float t, float dt);

    const std::vector<Lantern>& lanterns() const { return lanterns_; }
    // Whether lantern i overlapped another one after the last step (for the collision-circle view).
    bool overlapping(size_t i) const { return i < overlapping_.size() && overlapping_[i] != 0; }
    const LanternStats& stats() const { return stats_; }

private:
    struct SurfaceFit {
        float height;     // mean of the float's 4 corner heights, m
        glm::vec3 normal; // normal of the least-squares plane through the corners
    };

    SurfaceFit fitSurface(const Lantern& l, const WaveModel& waves, const WaveModel::Phases& ph,
                          const RippleHeights& ripples) const;
    void spawn(size_t i, const Params& params, const WaveModel& waves, const FlowField& flow,
               const RippleHeights& ripples, const WaveModel::Phases& ph, float t, bool initial);
    bool isFree(glm::vec2 xz, float radius, size_t self, float radiusScale) const;
    enum class StripExit { None, End, Side };
    StripExit stripExit(const Lantern& l, const Params& params, glm::vec2 dir) const;
    void rebuildHash(float cellSize);
    void resolveCollisions(const Params::LanternPhysics& phys, float cellSize);
    void measure(const Params& params, const FlowField& flow, float cellSize);
    void measureSpacing(glm::vec2 dir, float t);
    void measureFlicker(const Params::Flicker& p, float t);
    void resetSpacingBaseline();

    std::vector<Lantern> lanterns_;
    std::vector<glm::vec2> points_;
    std::vector<uint8_t> overlapping_;
    SpatialHash hash_;
    std::mt19937 rng_;
    glm::vec2 anchor_{0.0f};
    bool initialized_ = false;
    bool respawnAll_ = false;
    int stepsSinceSpacing_ = 0;
    int spacingSamples_ = 0; // spacing measurements since the baseline
    LanternStats stats_;
};

} // namespace sim
