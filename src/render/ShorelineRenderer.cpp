#include "render/ShorelineRenderer.h"

#include "gfx/Shader.h"
#include "render/SkyRenderer.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <random>
#include <vector>

namespace render {

namespace {

constexpr int kRidgeSegments = 192;
constexpr float kBaseDepth = 3.0f;  // the ridge base sits this far under the water, m
constexpr float kFrontRun = 2.5f;   // horizontal run per meter of height on the water side
constexpr float kBackRun = 4.0f;    // and on the far side
constexpr float kTipFade = 0.12f;   // fraction of the arc over which the headland tip rises
constexpr float kEndFade = 0.10f;   // fraction of the arc over which the far end sinks
constexpr float kMinShape = 0.3f;   // lowest profile value relative to the peak height

struct Octave {
    float cells;  // noise cells across the whole arc
    float weight; // weights sum to 1
};
constexpr std::array<Octave, 3> kProfileOctaves = {{{6.0f, 0.55f}, {17.0f, 0.3f}, {53.0f, 0.15f}}};

constexpr int kLightClusters = 9;
constexpr float kLightClusterFraction = 0.7f; // the rest are spread evenly along the shore
constexpr float kLightClusterSpread = 0.025f; // std dev in arc fraction
constexpr float kLightArcStart = 0.03f;
constexpr float kLightArcEnd = 0.85f;
constexpr float kHillLightFraction = 0.2f;    // share of lights up on the slope
constexpr float kWaterfrontMinY = 0.5f;       // m
constexpr float kWaterfrontMaxY = 4.0f;
constexpr float kHillMaxHeightFraction = 0.45f;
constexpr float kLightInset = 6.0f;           // m toward the viewer, keeps sprites in front of the face
constexpr float kWarmWhiteFraction = 0.17f;
constexpr float kCoolWhiteFraction = 0.08f;
constexpr glm::vec3 kWarmWhiteTint{1.0f, 1.3f, 2.0f}; // multiplies Params::Shore::lightColor
constexpr glm::vec3 kCoolWhiteTint{0.9f, 1.45f, 3.0f};
constexpr float kMinLightSize = 0.7f;
constexpr float kMaxLightSize = 1.4f;
constexpr float kFlickerSeedRange = 1000.0f;
constexpr float kReferenceFbHeight = 720.0f; // Params::Shore::lightSizePx is given at this height

struct RidgeVertex {
    glm::vec3 pos;
    float crest;
};

struct LightVertex {
    glm::vec3 pos;
    glm::vec3 tint;
    glm::vec2 sizeSeed;
};

uint32_t hashU32(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

float hash01(int32_t i, uint32_t seed) {
    return static_cast<float>(hashU32(static_cast<uint32_t>(i) ^ hashU32(seed)) >> 8) * (1.0f / 16777216.0f);
}

float smoothstep01(float edge0, float edge1, float x) {
    const float t = std::fmin(std::fmax((x - edge0) / (edge1 - edge0), 0.0f), 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// 1D value noise in [0, 1] (same construction as valueNoise1 in shaders/common/noise.glsl).
float valueNoise1(float x, uint32_t seed) {
    const float i = std::floor(x);
    const float f = x - i;
    const float u = f * f * (3.0f - 2.0f * f);
    const auto ii = static_cast<int32_t>(i);
    const float a = hash01(ii, seed);
    const float b = hash01(ii + 1, seed);
    return a + (b - a) * u;
}

} // namespace

bool ShorelineRenderer::init(gfx::ShaderLibrary& shaders, const Params::Shore& shore) {
    ridgeShader_ = &shaders.create("shoreline.vert", "shoreline.frag");
    SkyRenderer::attach(*ridgeShader_);
    lightShader_ = &shaders.create("city_lights.vert", "city_lights.frag");
    build(shore);
    return ridgeShader_->valid() && lightShader_->valid();
}

bool ShorelineRenderer::sameLayout(const Params::Shore& a, const Params::Shore& b) {
    return a.seed == b.seed && a.startAzimuthDeg == b.startAzimuthDeg && a.endAzimuthDeg == b.endAzimuthDeg &&
           a.startDistance == b.startDistance && a.endDistance == b.endDistance &&
           a.maxHeightDeg == b.maxHeightDeg && a.lightCount == b.lightCount;
}

ShorelineRenderer::RidgeSample ShorelineRenderer::sampleRidge(const Params::Shore& shore, float s) {
    const float az = glm::radians(shore.startAzimuthDeg + (shore.endAzimuthDeg - shore.startAzimuthDeg) * s);
    const float dist = shore.startDistance + (shore.endDistance - shore.startDistance) * s;

    float n = 0.0f;
    uint32_t octaveSeed = shore.seed;
    for (const Octave& o : kProfileOctaves) {
        n += o.weight * valueNoise1(s * o.cells, octaveSeed);
        octaveSeed = hashU32(octaveSeed + 1u);
    }
    const float envelope = smoothstep01(0.0f, kTipFade, s) * (1.0f - smoothstep01(1.0f - kEndFade, 1.0f, s));
    const float angle = glm::radians(shore.maxHeightDeg) * envelope * (kMinShape + (1.0f - kMinShape) * n);

    RidgeSample r;
    r.radial = glm::vec3(std::sin(az), 0.0f, -std::cos(az));
    r.distance = dist;
    r.height = std::tan(angle) * dist;
    return r;
}

void ShorelineRenderer::build(const Params::Shore& shore) {
    buildRidge(shore);
    buildLights(shore);
    built_ = shore;
}

void ShorelineRenderer::buildRidge(const Params::Shore& shore) {
    std::vector<RidgeVertex> verts;
    verts.reserve(static_cast<size_t>(kRidgeSegments + 1) * 3);
    for (int i = 0; i <= kRidgeSegments; ++i) {
        const RidgeSample r = sampleRidge(shore, static_cast<float>(i) / kRidgeSegments);
        const float frontDist = r.distance - r.height * kFrontRun;
        const float backDist = r.distance + r.height * kBackRun;
        verts.push_back({r.radial * frontDist + glm::vec3(0.0f, -kBaseDepth, 0.0f), 0.0f});
        verts.push_back({r.radial * r.distance + glm::vec3(0.0f, r.height, 0.0f), 1.0f});
        verts.push_back({r.radial * backDist + glm::vec3(0.0f, -kBaseDepth, 0.0f), 0.0f});
    }

    std::vector<uint32_t> idx;
    idx.reserve(static_cast<size_t>(kRidgeSegments) * 12);
    for (uint32_t i = 0; i < static_cast<uint32_t>(kRidgeSegments); ++i) {
        const uint32_t a = i * 3, b = (i + 1) * 3;
        for (uint32_t k = 0; k < 2; ++k) { // k = 0: water-facing side, k = 1: far side
            idx.insert(idx.end(), {a + k, b + k, b + k + 1, a + k, b + k + 1, a + k + 1});
        }
    }

    ridge_.create(GL_TRIANGLES, verts.data(), verts.size() * sizeof(RidgeVertex), sizeof(RidgeVertex),
                  {{0, 3, GL_FLOAT, GL_FALSE, offsetof(RidgeVertex, pos)},
                   {1, 1, GL_FLOAT, GL_FALSE, offsetof(RidgeVertex, crest)}},
                  idx.data(), idx.size());
}

void ShorelineRenderer::buildLights(const Params::Shore& shore) {
    std::mt19937 rng(hashU32(shore.seed ^ 0x5bd1e995u));
    std::uniform_real_distribution<float> u01(0.0f, 1.0f);
    std::normal_distribution<float> spread(0.0f, kLightClusterSpread);

    std::array<float, kLightClusters> centers{};
    for (float& c : centers) c = kLightArcStart + (kLightArcEnd - kLightArcStart) * u01(rng);

    std::vector<LightVertex> verts;
    verts.reserve(static_cast<size_t>(shore.lightCount));
    for (int i = 0; i < shore.lightCount; ++i) {
        float s = kLightArcStart + (kLightArcEnd - kLightArcStart) * u01(rng);
        if (u01(rng) < kLightClusterFraction) {
            const float c = centers[static_cast<size_t>(i) % centers.size()];
            s = glm::clamp(c + spread(rng), kLightArcStart, kLightArcEnd);
        }
        const RidgeSample r = sampleRidge(shore, s);

        float y = kWaterfrontMinY + (kWaterfrontMaxY - kWaterfrontMinY) * u01(rng);
        if (u01(rng) < kHillLightFraction) {
            const float top = std::fmax(r.height * kHillMaxHeightFraction, kWaterfrontMaxY);
            y = kWaterfrontMaxY + (top - kWaterfrontMaxY) * u01(rng);
        }
        // Point on the water-facing slope at height y (the slope runs from the submerged base to the crest).
        const float h = std::fmax(r.height, y);
        const float faceT = (y + kBaseDepth) / (h + kBaseDepth);
        const float dist = r.distance - h * kFrontRun * (1.0f - faceT) - kLightInset;

        const float pick = u01(rng);
        glm::vec3 tint(1.0f);
        if (pick < kCoolWhiteFraction) {
            tint = kCoolWhiteTint;
        } else if (pick < kCoolWhiteFraction + kWarmWhiteFraction) {
            tint = kWarmWhiteTint;
        }
        const float size = kMinLightSize + (kMaxLightSize - kMinLightSize) * u01(rng);
        verts.push_back({r.radial * dist + glm::vec3(0.0f, y, 0.0f), tint,
                         glm::vec2(size, u01(rng) * kFlickerSeedRange)});
    }

    if (verts.empty()) {
        lights_.destroy();
        return;
    }
    lights_.create(GL_POINTS, verts.data(), verts.size() * sizeof(LightVertex), sizeof(LightVertex),
                   {{0, 3, GL_FLOAT, GL_FALSE, offsetof(LightVertex, pos)},
                    {1, 3, GL_FLOAT, GL_FALSE, offsetof(LightVertex, tint)},
                    {2, 2, GL_FLOAT, GL_FALSE, offsetof(LightVertex, sizeSeed)}});
}

int ShorelineRenderer::drawRidge(const RenderContext& ctx) {
    const Params::Shore& shore = ctx.params.shore;
    if (!sameLayout(shore, built_)) build(shore);
    if (!ridgeShader_->valid()) return 0;

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    ridgeShader_->use();
    ridgeShader_->set("uViewProj", ctx.viewProj);
    ridgeShader_->set("uClipPlane", ctx.clipPlane);
    ridgeShader_->set("uCameraPos", ctx.cameraPos);
    ridgeShader_->set("uBaseColor", shore.baseColor);
    ridgeShader_->set("uCrestColor", shore.crestColor);
    ridgeShader_->set("uFogDensity", ctx.params.rendering.fogDensity);
    ridgeShader_->set("uHaze", shore.haze);
    ridge_.draw();
    return 1;
}

int ShorelineRenderer::drawLights(const RenderContext& ctx) {
    const Params::Shore& shore = ctx.params.shore;
    if (!lightShader_->valid() || !lights_.vao()) return 0;

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE); // additive light, coverage alpha unchanged
    glEnable(GL_PROGRAM_POINT_SIZE);
    lightShader_->use();
    lightShader_->set("uViewProj", ctx.viewProj);
    lightShader_->set("uClipPlane", ctx.clipPlane);
    lightShader_->set("uLightColor", shore.lightColor);
    lightShader_->set("uIntensity", shore.lightIntensity);
    lightShader_->set("uPointSize", shore.lightSizePx * static_cast<float>(ctx.fbHeight) / kReferenceFbHeight);
    lightShader_->set("uTime", ctx.time);
    lightShader_->set("uFlicker", shore.lightFlicker);
    lightShader_->set("uFlickerSpeed", shore.lightFlickerSpeed);
    lights_.draw();
    glDisable(GL_PROGRAM_POINT_SIZE);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    return 1;
}

} // namespace render
