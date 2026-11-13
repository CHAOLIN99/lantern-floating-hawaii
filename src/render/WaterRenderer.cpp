#include "render/WaterRenderer.h"

#include "gfx/GLCheck.h"
#include "gfx/Mesh.h"
#include "gfx/Shader.h"
#include "render/LightManager.h"
#include "render/SkyRenderer.h"
#include "sim/RippleSim.h"

#include <algorithm>
#include <cmath>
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
    farShader_ = &shaders.create("sky.vert", "far_water.frag");
    SkyRenderer::attach(*farShader_);
    attach(*farShader_);
    return shader_->valid() && farShader_->valid();
}

void WaterRenderer::bakeDetailNormals() {
    // Tileable "FFT-like" height from integer wave-number sinusoids, then finite-difference slopes.
    // Stored as RG16F (∂h/∂x, ∂h/∂z) so the water shader can add detail without a height texture.
    constexpr int N = kDetailSize;
    std::vector<float> height(static_cast<size_t>(N) * N, 0.0f);
    std::mt19937 rng(0xD07Au);
    auto rand01 = [&rng]() { return static_cast<float>(rng() >> 8) * (1.0f / 16777216.0f); };

    const int components = 56;
    for (int n = 0; n < components; ++n) {
        int kx = static_cast<int>(rng() % static_cast<unsigned>(N / 2));
        int kz = static_cast<int>(rng() % static_cast<unsigned>(N / 2));
        if (kx == 0 && kz == 0) {
            kx = 1;
        }
        // Random sign so waves travel both ways on the torus.
        if (rand01() < 0.5f) kx = -kx;
        if (rand01() < 0.5f) kz = -kz;
        const float kLen = (2.0f * kPi / static_cast<float>(N)) *
                          std::sqrt(static_cast<float>(kx * kx + kz * kz));
        // Phillips-like amplitude: suppress very long and very short modes on the tile.
        const float L = 18.0f;
        const float ell = 0.9f;
        float amp = std::exp(-1.0f / std::max(kLen * L * kLen * L, 1e-4f)) / std::max(kLen * kLen, 1e-5f);
        amp *= std::exp(-kLen * kLen * ell * ell);
        amp *= 0.55f + 0.9f * rand01();
        const float phase = 2.0f * kPi * rand01();
        for (int j = 0; j < N; ++j) {
            for (int i = 0; i < N; ++i) {
                const float theta =
                    2.0f * kPi *
                        (static_cast<float>(kx * i + kz * j) / static_cast<float>(N)) +
                    phase;
                height[static_cast<size_t>(j * N + i)] += amp * std::sin(theta);
            }
        }
    }

    std::vector<float> slopes(static_cast<size_t>(N) * N * 2);
    double sumVar = 0.0;
    for (int j = 0; j < N; ++j) {
        for (int i = 0; i < N; ++i) {
            const int i0 = (i - 1 + N) % N;
            const int i1 = (i + 1) % N;
            const int j0 = (j - 1 + N) % N;
            const int j1 = (j + 1) % N;
            // Derivative in units of height per UV (one tile = 1). World scale is applied in the
            // shader via the layer's UV frequency.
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
    detailSlopeVar_ = static_cast<float>(sumVar / static_cast<double>(N * N));
    // Normalize so mean ½|s|² ≈ 1; Params::detailStrength then sets the visual weight.
    const float inv = detailSlopeVar_ > 1e-8f ? 1.0f / std::sqrt(detailSlopeVar_) : 1.0f;
    for (float& s : slopes) s *= inv;
    detailSlopeVar_ = 1.0f;

    if (!detailNormal_) glGenTextures(1, &detailNormal_);
    glBindTexture(GL_TEXTURE_2D, detailNormal_);
    GL_CHECK(glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16F, N, N, 0, GL_RG, GL_FLOAT, slopes.data()));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    // Grazing / stretched UVs on the outer rings otherwise pick a single mip and look blocky.
    if (GLAD_GL_EXT_texture_filter_anisotropic) {
        GLfloat maxAniso = 1.0f;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &maxAniso);
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, std::min(maxAniso, 8.0f));
    }
    GL_CHECK(glGenerateMipmap(GL_TEXTURE_2D));
    glBindTexture(GL_TEXTURE_2D, 0);
}

void WaterRenderer::attach(gfx::Shader& shader) { shader.bindUniformBlock("WaveBlock", kWaveBinding); }

void WaterRenderer::setShadeUniforms(gfx::Shader& shader, const RenderContext& ctx) {
    const Params::Rendering& r = ctx.params.rendering;
    shader.set("uCameraPos", ctx.cameraPos);
    shader.set("uDeepColor", r.waterDeepColor);
    shader.set("uF0", r.fresnelF0);
    shader.set("uFogDensity", r.fogDensity);
    shader.set("uReflectionSunScale", r.reflectionSunScale);
    shader.set("uSunSpec", glm::vec4(r.sunSpecIntensity, r.sunSpecPower, r.sunGlowIntensity, r.sunGlowPower));
    shader.set("uSlopeVar", glm::vec4(r.slopeVarianceBase, r.slopeVarianceScale, r.slopeVarianceDistance,
                                      r.skyRoughScale));
    shader.set("uHorizonFog",
               glm::vec4(r.horizonFogStrength, glm::radians(r.horizonFogAngleDeg), r.meshEdgeFadeStart, 0.0f));
    // Ocean realism Step 4: crest SSS, view-dependent deep color, specular AA.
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
    if (r.wireframeWater) glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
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

    // Detail normals: unit 2. Scales/speeds/angles packed for three scrolling layers.
    shader_->set("uDetailNormal", 2);
    shader_->set("uDetailEnabled", w.detailNormals ? 1 : 0);
    shader_->set("uDetailScales", glm::vec4(w.detailScale0, w.detailScale1, w.detailScale2, w.detailStrength));
    shader_->set("uDetailSpeeds", glm::vec4(w.detailSpeed0, w.detailSpeed1, w.detailSpeed2, 0.0f));
    shader_->set("uDetailAngles",
                 glm::vec4(glm::radians(w.detailAngle0Deg), glm::radians(w.detailAngle1Deg),
                           glm::radians(w.detailAngle2Deg), 0.0f));
    shader_->set("uDetailFade", glm::vec4(w.detailFadeStart, w.detailFadeEnd, w.detailVariance, detailSlopeVar_));

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, reflection != 0 ? reflection : noReflection_);
    // Unit 1: ripple height field (extra height in the vertex shader, normal tilt in the fragment).
    ctx.ripples.setUniforms(*shader_, 1, ctx.params.ripples.enabled);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, detailNormal_);

    grid_.draw();
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    if (r.wireframeWater) glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    return 1;
}

int WaterRenderer::drawFar(const RenderContext& ctx, gfx::FullscreenTriangle& fullscreen) {
    const Params::Rendering& r = ctx.params.rendering;
    if (!r.farWater || !farShader_ || !farShader_->valid()) return 0;

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
    farShader_->use();
    farShader_->set("uInvProj", glm::inverse(ctx.proj));
    farShader_->set("uInvView", glm::inverse(ctx.view));
    farShader_->set("uViewProj", ctx.viewProj);
    setShadeUniforms(*farShader_, ctx);
    fullscreen.draw();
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
