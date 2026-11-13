#include "render/WaterRenderer.h"

#include "gfx/GLCheck.h"
#include "gfx/Shader.h"
#include "render/SkyRenderer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace render {

namespace {

constexpr int kMinInnerCells = 16;
constexpr int kMaxInnerCells = 1024;

} // namespace

WaterRenderer::~WaterRenderer() {
    if (ubo_) glDeleteBuffers(1, &ubo_);
}

bool WaterRenderer::init(gfx::ShaderLibrary& shaders, const Params::Rendering& r) {
    glGenBuffers(1, &ubo_);
    glBindBuffer(GL_UNIFORM_BUFFER, ubo_);
    GL_CHECK(glBufferData(GL_UNIFORM_BUFFER, sizeof(sim::WaveBlock), nullptr, GL_DYNAMIC_DRAW));
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
    glBindBufferBase(GL_UNIFORM_BUFFER, kWaveBinding, ubo_);

    buildGrid(r);
    shader_ = &shaders.create("water.vert", "water.frag");
    SkyRenderer::attach(*shader_);
    attach(*shader_);
    return shader_->valid();
}

void WaterRenderer::attach(gfx::Shader& shader) { shader.bindUniformBlock("WaveBlock", kWaveBinding); }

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

int WaterRenderer::draw(const RenderContext& ctx) {
    const Params::Rendering& r = ctx.params.rendering;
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
    shader_->set("uCenter", gridCenter(ctx));
    shader_->set("uCameraPos", ctx.cameraPos);
    shader_->set("uDeepColor", r.waterDeepColor);
    shader_->set("uF0", r.fresnelF0);
    shader_->set("uFogDensity", r.fogDensity);
    shader_->set("uReflectionSunScale", r.reflectionSunScale);
    shader_->set("uSunSpec", glm::vec4(r.sunSpecIntensity, r.sunSpecPower, r.sunGlowIntensity, r.sunGlowPower));
    grid_.draw();
    if (r.wireframeWater) glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    return 1;
}

void WaterRenderer::drawSurface(gfx::Shader& shader, const RenderContext& ctx) const {
    shader.set("uCenter", gridCenter(ctx));
    grid_.draw();
}

// Snapping to the inner cell size keeps the fine vertices at fixed world positions (no swimming).
glm::vec2 WaterRenderer::gridCenter(const RenderContext& ctx) {
    const float c = std::max(ctx.params.rendering.waterCellSize, 0.01f);
    return {std::floor(ctx.cameraPos.x / c) * c, std::floor(ctx.cameraPos.z / c) * c};
}

} // namespace render
