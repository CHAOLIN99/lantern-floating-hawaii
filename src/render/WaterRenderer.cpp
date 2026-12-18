#include "render/WaterRenderer.h"

#include "gfx/GLCheck.h"
#include "gfx/GLPlatform.h"
#include "gfx/Mesh.h"
#include "gfx/Shader.h"
#include "render/LightManager.h"
#include "render/SkyRenderer.h"
#include "sim/RippleSim.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <random>
#include <vector>

namespace render {

namespace {

constexpr int kMinInnerCells = 16;
constexpr int kMaxInnerCells = 1024;
constexpr float kPi = 3.14159265f;

} // namespace

WaterRenderer::~WaterRenderer() {
    if (ubo_) glDeleteBuffers(1, &ubo_);
    if (noReflection_) glDeleteTextures(1, &noReflection_);
    if (detailNormal_) glDeleteTextures(1, &detailNormal_);
}

bool WaterRenderer::init(gfx::ShaderLibrary& shaders, const Params::Rendering& r) {
    // Bound instead of a reflection target when there is none: the sampler must always see a
    // complete texture, even when the shader skips it.
    const float clear[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    glGenTextures(1, &noReflection_);
    glBindTexture(GL_TEXTURE_2D, noReflection_);
    GL_CHECK(glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, 1, 1, 0, GL_RGBA, GL_FLOAT, clear));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);

    bakeDetailNormals();

    glGenBuffers(1, &ubo_);
    glBindBuffer(GL_UNIFORM_BUFFER, ubo_);
    GL_CHECK(glBufferData(GL_UNIFORM_BUFFER, sizeof(sim::WaveBlock), nullptr, GL_DYNAMIC_DRAW));
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
    glBindBufferBase(GL_UNIFORM_BUFFER, kWaveBinding, ubo_);

    buildGrid(r);
    shader_ = &shaders.create("water.vert", "water.frag");
    SkyRenderer::attach(*shader_);
    LightManager::attach(*shader_);
    attach(*shader_);
    buildFarRing();
    farShader_ = &shaders.create("far_water.vert", "far_water.frag");
    SkyRenderer::attach(*farShader_);
    attach(*farShader_);
    return shader_->valid() && farShader_->valid();
}

// Four trapezoids from a square just inside the grid edge (w = 1, scaled in far_water.vert) to
// the points at infinity in the same directions (w = 0), which project onto the horizon.
void WaterRenderer::buildFarRing() {
    const float c[4][2] = {{-1.0f, -1.0f}, {1.0f, -1.0f}, {1.0f, 1.0f}, {-1.0f, 1.0f}};
    std::vector<float> v;
    for (int w = 1; w >= 0; --w) {
        for (const auto& p : c) v.insert(v.end(), {p[0], p[1], static_cast<float>(w)});
    }
    std::vector<uint32_t> idx;
    for (uint32_t i = 0; i < 4; ++i) {
        const uint32_t j = (i + 1) % 4;
        idx.insert(idx.end(), {i, j, j + 4, i, j + 4, i + 4}); // inner i, inner j, outer j, outer i
    }
    farRing_.create(GL_TRIANGLES, v.data(), v.size() * sizeof(float), 3 * sizeof(float),
                    {{0, 3, GL_FLOAT, GL_FALSE, 0}}, idx.data(), idx.size());
}

void WaterRenderer::bakeDetailNormals() {
    // Dispersive Tessendorf / JONSWAP-like detail: many short waves with ω = √(gk) (+ capillary),
    // baked as a seamless looping GL_TEXTURE_2D_ARRAY of slope fields. Each mode's ω is quantized
    // to a multiple of 2π/T so the pattern evolves (no rigid sliding sheet) and loops over T.
    constexpr int N = kDetailSize;
    constexpr int F = kDetailLayers;
    constexpr float T = kDetailLoopPeriod;
    constexpr float tileMeters = 8.0f; // physical size of one UV tile
    // Keep the tile high-pass: wavelengths ≳ 1.5 m read as blotchy "oil patches" from the high
    // camera; Gerstner already covers that band.
    constexpr float minLambda = 0.06f;
    constexpr float maxLambda = 1.4f;
    constexpr float gravity = sim::WaveModel::kGravity;
    constexpr float capillary = 0.074f; // σ/ρ → ω² = gk + (σ/ρ)k³
    constexpr float twoPi = 2.0f * kPi;
    const float dOmega = twoPi / T;
    const float kScale = twoPi / tileMeters; // |k| = kScale * |n|

    struct Mode {
        int nx = 0;
        int nz = 0;
        float amp = 0.0f;
        float omega = 0.0f;
        float phase = 0.0f;
    };

    std::mt19937 rng(0xD07Au);
    auto rand01 = [&rng]() { return static_cast<float>(rng() >> 8) * (1.0f / 16777216.0f); };

    // Wind along +Z toward the horizon (matches Gerstner wind ≈ 10° from -Z → nearly +Z travel).
    const float windAngle = glm::radians(10.0f);
    const glm::vec2 windDir(std::sin(windAngle), -std::cos(windAngle));

    std::vector<Mode> modes;
    modes.reserve(96);
    const int attempts = 220;
    for (int n = 0; n < attempts && static_cast<int>(modes.size()) < 96; ++n) {
        int nx = static_cast<int>(rng() % static_cast<unsigned>(N / 2));
        int nz = static_cast<int>(rng() % static_cast<unsigned>(N / 2));
        if (nx == 0 && nz == 0) nx = 1;
        if (rand01() < 0.5f) nx = -nx;
        if (rand01() < 0.5f) nz = -nz;

        const float nLen = std::sqrt(static_cast<float>(nx * nx + nz * nz));
        const float k = kScale * nLen;
        const float lambda = twoPi / std::max(k, 1e-5f);
        if (lambda < minLambda || lambda > maxLambda) continue;

        glm::vec2 kHat(static_cast<float>(nx), static_cast<float>(nz));
        kHat /= nLen;
        const float align = glm::dot(kHat, windDir);
        // Strongly favor down-wind / cross-wind; only a weak opposing remnant (no full reverse sheet).
        const float dirW = align >= 0.0f ? (0.15f + 0.85f * align * align) : (0.08f * align * align);
        if (dirW < 1e-4f) continue;

        float omega = std::sqrt(gravity * k + capillary * k * k * k);
        int ticks = static_cast<int>(std::lround(omega / dOmega));
        ticks = std::max(ticks, 1);
        omega = static_cast<float>(ticks) * dOmega;

        // Phillips-like amplitude on the tile, cut long/short extremes, times directional weight.
        const float Lph = 6.0f;
        const float ell = 0.12f;
        float amp = std::exp(-1.0f / std::max((k * Lph) * (k * Lph), 1e-4f)) / std::max(k * k, 1e-5f);
        amp *= std::exp(-k * k * ell * ell);
        amp *= dirW * (0.55f + 0.9f * rand01());

        Mode m;
        m.nx = nx;
        m.nz = nz;
        m.amp = amp;
        m.omega = omega;
        m.phase = twoPi * rand01();
        modes.push_back(m);
    }

    std::vector<float> height(static_cast<size_t>(N) * N);
    std::vector<float> slopes(static_cast<size_t>(N) * N * 2);
    std::vector<float> allLayers(static_cast<size_t>(F) * N * N * 2);

    double sumVar = 0.0;
    for (int f = 0; f < F; ++f) {
        const float t = (static_cast<float>(f) / static_cast<float>(F)) * T;
        std::fill(height.begin(), height.end(), 0.0f);
        for (const Mode& m : modes) {
            for (int j = 0; j < N; ++j) {
                for (int i = 0; i < N; ++i) {
                    const float theta =
                        twoPi * (static_cast<float>(m.nx * i + m.nz * j) / static_cast<float>(N)) -
                        m.omega * t + m.phase;
                    height[static_cast<size_t>(j * N + i)] += m.amp * std::sin(theta);
                }
            }
        }
        for (int j = 0; j < N; ++j) {
            for (int i = 0; i < N; ++i) {
                const int i0 = (i - 1 + N) % N;
                const int i1 = (i + 1) % N;
                const int j0 = (j - 1 + N) % N;
                const int j1 = (j + 1) % N;
                // ∂h/∂u in UV units (one tile = 1). Strength is applied in the shader.
                const float dhdu = 0.5f * (height[static_cast<size_t>(j * N + i1)] -
                                           height[static_cast<size_t>(j * N + i0)]);
                const float dhdv = 0.5f * (height[static_cast<size_t>(j1 * N + i)] -
                                           height[static_cast<size_t>(j0 * N + i)]);
                const size_t o = static_cast<size_t>(j * N + i) * 2;
                slopes[o] = dhdu;
                slopes[o + 1] = dhdv;
                sumVar += 0.5 * (static_cast<double>(dhdu) * dhdu + static_cast<double>(dhdv) * dhdv);
            }
        }
        const size_t layerBase = static_cast<size_t>(f) * N * N * 2;
        std::copy(slopes.begin(), slopes.end(), allLayers.begin() + static_cast<std::ptrdiff_t>(layerBase));
    }

    // Normalise so the baked slopes have unit mean ½|s|²; the shader relies on that.
    const float slopeVar = static_cast<float>(sumVar / static_cast<double>(F * N * N));
    const float inv = slopeVar > 1e-8f ? 1.0f / std::sqrt(slopeVar) : 1.0f;
    for (float& s : allLayers) s *= inv;

    if (!detailNormal_) glGenTextures(1, &detailNormal_);
    glBindTexture(GL_TEXTURE_2D_ARRAY, detailNormal_);
    GL_CHECK(glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RG16F, N, N, F, 0, GL_RG, GL_FLOAT, nullptr));
    for (int f = 0; f < F; ++f) {
        const size_t layerBase = static_cast<size_t>(f) * N * N * 2;
        GL_CHECK(glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, f, N, N, 1, GL_RG, GL_FLOAT,
                                 allLayers.data() + layerBase));
    }
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
    // Layer coordinate is discrete; clamp so blend stays within the array.
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    if (gfx::anisotropicFilteringAvailable()) {
        GLfloat maxAniso = 1.0f;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &maxAniso);
        glTexParameterf(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_ANISOTROPY_EXT, std::min(maxAniso, 8.0f));
    }
    GL_CHECK(glGenerateMipmap(GL_TEXTURE_2D_ARRAY));
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
}

void WaterRenderer::attach(gfx::Shader& shader) { shader.bindUniformBlock("WaveBlock", kWaveBinding); }

void WaterRenderer::setShadeUniforms(gfx::Shader& shader, const RenderContext& ctx) {
    const Params::Rendering& r = ctx.params.rendering;
    shader.set("uCameraPos", ctx.cameraPos);
    shader.set("uDeepColor", r.waterDeepColor);
    shader.set("uF0", r.fresnelF0);
    shader.set("uFogDensity", r.fogDensity);
    shader.set("uReflectionSunScale", r.reflectionSunScale);
    shader.set("uSunSpec", glm::vec2(r.sunSpecIntensity, r.sunGlowIntensity));
    shader.set("uSlopeVar", glm::vec4(r.slopeVarianceBase, r.slopeVarianceScale, r.slopeVarianceDistance,
                                      r.skyRoughScale));
    shader.set("uHorizonFog",
               glm::vec4(r.horizonFogStrength, glm::radians(r.horizonFogAngleDeg), r.meshEdgeFadeStart, 0.0f));
    // Shade uniforms: see water_shade.glsl.
    shader.set("uSssColor", r.waterSssColor);
    shader.set("uSss", glm::vec4(r.waterSssStrength, r.waterSssPower, r.waterSssCrestPower, 0.0f));
    shader.set("uDeepNadir", r.waterDeepNadirColor);
    shader.set("uDeepView",
               glm::vec4(r.waterDeepNadirStrength, r.waterDeepNadirPower, r.waterDeepNadirFadeM, 0.0f));
    shader.set("uSpecAa", glm::vec2(r.specularAaScale, r.specularAaClamp));
}

void WaterRenderer::uploadWaves(const sim::WaveBlock& block) {
    glBindBuffer(GL_UNIFORM_BUFFER, ubo_);
    GL_CHECK(glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(sim::WaveBlock), &block));
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

void WaterRenderer::buildGrid(const Params::Rendering& r) {
    const int n = std::clamp(r.waterInnerCells / 2 * 2, kMinInnerCells, kMaxInnerCells);
    const int half = n / 2;
    const float c = std::max(r.waterCellSize, 0.01f);
    const float innerHalf = static_cast<float>(half) * c;

    std::vector<glm::vec2> verts;
    std::vector<uint32_t> idx;
    auto offset = [&](int i, int j) {
        return glm::vec2(static_cast<float>(i - half) * c, static_cast<float>(j - half) * c);
    };

    // Inner patch: (n + 1)^2 vertices on the cell lattice.
    const int row = n + 1;
    verts.reserve(static_cast<size_t>(row) * row);
    for (int j = 0; j <= n; ++j) {
        for (int i = 0; i <= n; ++i) verts.push_back(offset(i, j));
    }
    for (int j = 0; j < n; ++j) {
        for (int i = 0; i < n; ++i) {
            const uint32_t a = static_cast<uint32_t>(j * row + i);
            const uint32_t b = a + 1;
            const uint32_t d = a + static_cast<uint32_t>(row);
            const uint32_t e = d + 1;
            idx.insert(idx.end(), {a, b, e, a, e, d});
        }
    }

    // Boundary loop of the patch (4n vertices, counter-clockwise). Ring 0 is this loop itself.
    std::vector<glm::ivec2> loop;
    loop.reserve(static_cast<size_t>(4 * n));
    for (int k = 0; k < n; ++k) loop.emplace_back(k, 0);
    for (int k = 0; k < n; ++k) loop.emplace_back(n, k);
    for (int k = 0; k < n; ++k) loop.emplace_back(n - k, n);
    for (int k = 0; k < n; ++k) loop.emplace_back(0, n - k);
    const size_t loopSize = loop.size();

    std::vector<uint32_t> prev(loopSize);
    for (size_t k = 0; k < loopSize; ++k) prev[k] = static_cast<uint32_t>(loop[k].y * row + loop[k].x);

    // Rings: each is the boundary loop scaled by s; s grows so that the radial step is
    // `waterRingStretch` times the tangential vertex spacing (c * s).
    const float growth = 1.0f + std::max(r.waterRingStretch, 0.25f) * c / innerHalf;
    const float maxScale = std::max(r.waterHalfSize / innerHalf, 1.0f);
    float s = 1.0f;
    std::vector<uint32_t> cur(loopSize);
    while (s < maxScale) {
        s = std::min(s * growth, maxScale);
        for (size_t k = 0; k < loopSize; ++k) {
            cur[k] = static_cast<uint32_t>(verts.size());
            verts.push_back(offset(loop[k].x, loop[k].y) * s);
        }
        for (size_t k = 0; k < loopSize; ++k) {
            const size_t k1 = (k + 1) % loopSize;
            idx.insert(idx.end(), {prev[k], prev[k1], cur[k1], prev[k], cur[k1], cur[k]});
        }
        prev.swap(cur);
    }

    grid_.create(GL_TRIANGLES, verts.data(), verts.size() * sizeof(glm::vec2), sizeof(glm::vec2),
                 {{0, 2, GL_FLOAT, GL_FALSE, 0}}, idx.data(), idx.size());
    vertexCount_ = static_cast<int>(verts.size());
    triangleCount_ = static_cast<int>(idx.size() / 3);

    builtCell_ = r.waterCellSize;
    builtInner_ = r.waterInnerCells;
    builtStretch_ = r.waterRingStretch;
    builtHalfSize_ = r.waterHalfSize;
}

int WaterRenderer::draw(const RenderContext& ctx, GLuint reflection) {
    const Params::Rendering& r = ctx.params.rendering;
    const Params::Waves& w = ctx.params.waves;
    const Params::Reflection& refl = ctx.params.reflection;
    const Params::Lights& lights = ctx.params.lights;
    if (r.waterCellSize != builtCell_ || r.waterInnerCells != builtInner_ || r.waterRingStretch != builtStretch_ ||
        r.waterHalfSize != builtHalfSize_) {
        buildGrid(r);
    }
    if (!shader_->valid()) return 0;

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    if (r.wireframeWater) gfx::setPolygonMode(GL_LINE);
    shader_->use();
    shader_->set("uViewProj", ctx.viewProj);
    const glm::vec2 center = gridCenter(ctx);
    shader_->set("uCenter", center);
    shader_->set("uWaterHalfSize", r.waterHalfSize);
    shader_->set("uTime", ctx.time);
    setShadeUniforms(*shader_, ctx);
    shader_->set("uReflectMip", glm::vec4(r.reflectionMipScale, r.reflectionAniso, 0.0f, 0.0f));

    // Camera axes on the water plane, for the screen-space reflection offset.
    glm::vec2 right(ctx.view[0][0], ctx.view[2][0]);
    glm::vec2 forward(-ctx.view[0][2], -ctx.view[2][2]);
    right = glm::length(right) > 1e-4f ? glm::normalize(right) : glm::vec2(1.0f, 0.0f);
    forward = glm::length(forward) > 1e-4f ? glm::normalize(forward) : glm::vec2(-right.y, right.x);
    shader_->set("uReflection", 0);
    shader_->set("uReflectionEnabled", reflection != 0 ? 1 : 0);
    shader_->set("uInvViewport",
                 glm::vec2(1.0f / static_cast<float>(ctx.fbWidth), 1.0f / static_cast<float>(ctx.fbHeight)));
    shader_->set("uViewRightXZ", right);
    shader_->set("uViewForwardXZ", forward);
    shader_->set("uReflectDistort", glm::vec2(refl.distortH, refl.distortV));
    shader_->set("uReflectWeight", glm::vec2(refl.strength, refl.minFresnel));
    shader_->set("uLightSpec", glm::vec2(lights.waterSpecular, lights.waterShininess));

    // Dispersive detail normals: unit 2 as a looping TEXTURE_2D_ARRAY (no rigid UV scroll).
    shader_->set("uDetailNormal", 2);
    shader_->set("uDetailEnabled", w.detailNormals ? 1 : 0);
    shader_->set("uDetailScales", glm::vec4(w.detailScale0, w.detailScale1, w.detailScale2, w.detailStrength));
    shader_->set("uDetailAngles",
                 glm::vec4(glm::radians(w.detailAngle0Deg), glm::radians(w.detailAngle1Deg),
                           glm::radians(w.detailAngle2Deg), 0.0f));
    shader_->set("uDetailFade", glm::vec3(w.detailFadeStart, std::max(w.detailFadeEnd, w.detailFadeStart + 0.01f), w.detailVariance));
    // Loop period is fixed by the bake (ω quantized to 2π/T).
    shader_->set("uDetailLoop", glm::vec2(kDetailLoopPeriod, static_cast<float>(kDetailLayers)));

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, reflection != 0 ? reflection : noReflection_);
    // Unit 1: ripple height field (extra height in the vertex shader, normal tilt in the fragment).
    ctx.ripples.setUniforms(*shader_, 1, ctx.params.ripples.enabled);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D_ARRAY, detailNormal_);

    grid_.draw();
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    if (r.wireframeWater) gfx::setPolygonMode(GL_FILL);
    return 1;
}

int WaterRenderer::drawFar(const RenderContext& ctx) {
    const Params::Rendering& r = ctx.params.rendering;
    if (!r.farWater || !farShader_ || !farShader_->valid()) return 0;

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
    // The ring's outer vertices lie at infinity, past the far plane (far_water.vert without it).
    if (gfx::depthClampAvailable()) glEnable(GL_DEPTH_CLAMP);
    GLint viewport[4] = {};
    glGetIntegerv(GL_VIEWPORT, viewport);
    farShader_->use();
    farShader_->set("uInvProj", glm::inverse(ctx.proj));
    farShader_->set("uInvView", glm::inverse(ctx.view));
    farShader_->set("uInvViewport", glm::vec2(1.0f / static_cast<float>(viewport[2]),
                                              1.0f / static_cast<float>(viewport[3])));
    farShader_->set("uViewProj", ctx.viewProj);
    farShader_->set("uCenter", gridCenter(ctx));
    farShader_->set("uWaterHalfSize", r.waterHalfSize);
    setShadeUniforms(*farShader_, ctx);
    farRing_.draw();
    if (gfx::depthClampAvailable()) glDisable(GL_DEPTH_CLAMP);
    return 1;
}

void WaterRenderer::drawSurface(gfx::Shader& shader, const RenderContext& ctx) const {
    // Wave-check probes must see only the Gerstner surface (no ripple contribution).
    shader.set("uCenter", gridCenter(ctx));
    shader.set("uRippleEnabled", 0);
    grid_.draw();
}

// Snapping to the inner cell size keeps the fine vertices at fixed world positions (no swimming).
glm::vec2 WaterRenderer::gridCenter(const RenderContext& ctx) {
    const float c = std::max(ctx.params.rendering.waterCellSize, 0.01f);
    return {std::floor(ctx.cameraPos.x / c) * c, std::floor(ctx.cameraPos.z / c) * c};
}

} // namespace render
