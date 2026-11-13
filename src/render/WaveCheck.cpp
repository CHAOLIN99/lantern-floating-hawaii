#include "render/WaveCheck.h"

#include "gfx/GLCheck.h"
#include "gfx/Mesh.h"
#include "gfx/Shader.h"
#include "render/DebugLines.h"
#include "render/WaterRenderer.h"
#include "sim/WaveModel.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace render {

namespace {

constexpr float kMinDistance = 3.0f;   // m from the camera, sampling range for the points
constexpr float kMaxDistance = 60.0f;
constexpr float kMaxBearing = 1.2f;    // rad either side of the view heading
constexpr float kScreenMargin = 0.95f; // accepted |NDC| range, keeps markers off the edges
constexpr int kAttemptsPerPoint = 200;
constexpr float kProbeHalfExtent = 0.005f; // m covered by half of the one-pixel top-down probe
constexpr float kProbeDepthScale = 0.01f;  // clip z per meter of height (heights stay well inside +-100 m)
constexpr float kMarkerBelow = 0.1f;   // needle length under the marker, m (hidden by the water)
constexpr float kMarkerAbove = 0.35f;  // needle length above the marker
constexpr float kMarkerArm = 0.08f;    // half-length of the cross in the tangent plane
constexpr glm::vec3 kPassColor{0.05f, 0.9f, 0.1f};
constexpr glm::vec3 kFailColor{1.2f, 0.05f, 0.05f};
constexpr glm::vec3 kUnmeasuredColor{1.0f, 0.8f, 0.05f};

// Top-down orthographic projection that maps world XZ `p` to the center of a one-pixel viewport.
glm::mat4 probeProjection(glm::vec2 p) {
    const float s = 1.0f / kProbeHalfExtent;
    glm::mat4 m(0.0f);
    m[0][0] = s;                 // world x -> clip x
    m[2][1] = s;                 // world z -> clip y
    m[1][2] = -kProbeDepthScale; // world y -> clip z
    m[3] = glm::vec4(-p.x * s, -p.y * s, 0.0f, 1.0f);
    return m;
}

} // namespace

WaveCheck::~WaveCheck() {
    if (pointTex_) glDeleteTextures(1, &pointTex_);
}

bool WaveCheck::init(gfx::ShaderLibrary& shaders) {
    if (!target_.create(kPoints, 1, GL_RGBA32F, false)) return false;
    glGenTextures(1, &pointTex_);
    glBindTexture(GL_TEXTURE_2D, pointTex_);
    GL_CHECK(glTexImage2D(GL_TEXTURE_2D, 0, GL_RG32F, kPoints, 1, 0, GL_RG, GL_FLOAT, nullptr));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    gpuShader_ = &shaders.create("fullscreen.vert", "wave_check.frag");
    WaterRenderer::attach(*gpuShader_);
    surfaceShader_ = &shaders.create("water.vert", "water_surface.frag");
    WaterRenderer::attach(*surfaceShader_);
    return gpuShader_->valid() && surfaceShader_->valid();
}

void WaveCheck::clear() {
    points_.clear();
    pointError_.clear();
    result_ = WaveCheckResult{};
}

void WaveCheck::pickPoints(const RenderContext& ctx) {
    std::mt19937 rng(0x5eedu + runs_);
    auto rand01 = [&rng]() { return static_cast<float>(rng() >> 8) * (1.0f / 16777216.0f); };

    const glm::vec3 forward = -glm::vec3(glm::inverse(ctx.view)[2]);
    glm::vec2 heading(forward.x, forward.z);
    heading = glm::length(heading) > 1e-4f ? glm::normalize(heading) : glm::vec2(0.0f, -1.0f);
    const glm::vec2 cam(ctx.cameraPos.x, ctx.cameraPos.z);

    points_.clear();
    const int maxAttempts = kPoints * kAttemptsPerPoint;
    for (int attempt = 0; attempt < maxAttempts && static_cast<int>(points_.size()) < kPoints; ++attempt) {
        // Uniform over the area of the sector.
        const float d = std::sqrt(kMinDistance * kMinDistance +
                                  rand01() * (kMaxDistance * kMaxDistance - kMinDistance * kMinDistance));
        const float bearing = kMaxBearing * (2.0f * rand01() - 1.0f);
        const float cb = std::cos(bearing), sb = std::sin(bearing);
        const glm::vec2 dir(heading.x * cb - heading.y * sb, heading.x * sb + heading.y * cb);
        const glm::vec2 p = cam + dir * d;

        const float h = ctx.waves.sample(p, ctx.time).height;
        const glm::vec4 clip = ctx.viewProj * glm::vec4(p.x, h, p.y, 1.0f);
        if (clip.w <= 0.0f) continue;
        const glm::vec2 ndc = glm::vec2(clip) / clip.w;
        if (std::abs(ndc.x) > kScreenMargin || std::abs(ndc.y) > kScreenMargin) continue;
        points_.push_back(p);
    }
    // Looking away from the water: the remaining points go anywhere near the camera (off screen).
    while (static_cast<int>(points_.size()) < kPoints) {
        points_.push_back(cam + glm::vec2(rand01() - 0.5f, rand01() - 0.5f) * (2.0f * kMaxDistance));
    }
}

void WaveCheck::run(const RenderContext& ctx, const WaterRenderer& water, const gfx::Framebuffer& scene,
                    gfx::FullscreenTriangle& fullscreen) {
    if (!pending_) return;
    pending_ = false;
    ++runs_;
    pickPoints(ctx);

    WaveCheckResult r;
    r.valid = true;
    r.time = ctx.time;
    r.points = kPoints;
    std::vector<glm::vec3> markers(points_.size());
    for (size_t i = 0; i < points_.size(); ++i) {
        const sim::WaveSample s = ctx.waves.sample(points_[i], ctx.time);
        markers[i] = glm::vec3(points_[i].x, s.height, points_[i].y);
        r.maxResidual = std::max(r.maxResidual, s.residual);
    }
    result_ = r;

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    measureMesh(ctx, water, markers);
    result_.maxGpuError = measureGpu(fullscreen, markers);
    scene.bind();
    glEnable(GL_DEPTH_TEST);
}

void WaveCheck::measureMesh(const RenderContext& ctx, const WaterRenderer& water,
                            const std::vector<glm::vec3>& markers) {
    pointError_.assign(markers.size(), -1.0f);
    if (!surfaceShader_->valid()) return;

    target_.bind();
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    surfaceShader_->use();
    for (size_t i = 0; i < markers.size(); ++i) {
        glViewport(static_cast<GLint>(i), 0, 1, 1);
        surfaceShader_->set("uViewProj", probeProjection(glm::vec2(markers[i].x, markers[i].z)));
        water.drawSurface(*surfaceShader_, ctx);
    }
    std::vector<glm::vec4> mesh(markers.size());
    GL_CHECK(glReadPixels(0, 0, static_cast<GLsizei>(markers.size()), 1, GL_RGBA, GL_FLOAT, mesh.data()));

    double sum = 0.0;
    for (size_t i = 0; i < markers.size(); ++i) {
        if (mesh[i].w <= 0.0f) continue; // outside the water grid
        const float err = std::abs(markers[i].y - mesh[i].y);
        pointError_[i] = err;
        sum += err;
        ++result_.meshPoints;
        result_.maxMeshError = std::max(result_.maxMeshError, err);
    }
    if (result_.meshPoints > 0) result_.meanMeshError = static_cast<float>(sum / result_.meshPoints);
}

float WaveCheck::measureGpu(gfx::FullscreenTriangle& fullscreen, const std::vector<glm::vec3>& markers) {
    if (!gpuShader_->valid()) return 1e9f;

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, pointTex_);
    GL_CHECK(glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, kPoints, 1, GL_RG, GL_FLOAT, points_.data()));

    target_.bind();
    gpuShader_->use();
    gpuShader_->set("uPoints", 0);
    fullscreen.draw();

    std::vector<glm::vec4> gpu(static_cast<size_t>(kPoints));
    GL_CHECK(glReadPixels(0, 0, kPoints, 1, GL_RGBA, GL_FLOAT, gpu.data()));
    glBindTexture(GL_TEXTURE_2D, 0);

    float maxErr = 0.0f;
    for (size_t i = 0; i < markers.size(); ++i) maxErr = std::max(maxErr, std::abs(gpu[i].x - markers[i].y));
    return maxErr;
}

void WaveCheck::addMarkers(const RenderContext& ctx, DebugLines& lines) const {
    for (size_t i = 0; i < points_.size(); ++i) {
        const sim::WaveSample s = ctx.waves.sample(points_[i], ctx.time);
        const glm::vec3 m(points_[i].x, s.height, points_[i].y);
        const glm::vec3& n = s.normal;
        const float err = i < pointError_.size() ? pointError_[i] : -1.0f;
        const glm::vec3 color = err < 0.0f ? kUnmeasuredColor
                                : err < WaveCheckResult::kTolerance ? kPassColor
                                                                    : kFailColor;
        lines.add(m - n * kMarkerBelow, m + n * kMarkerAbove, color);
        const glm::vec3 t1 = glm::normalize(glm::cross(n, glm::vec3(0.0f, 0.0f, 1.0f)));
        const glm::vec3 t2 = glm::cross(t1, n);
        lines.add(m - t1 * kMarkerArm, m + t1 * kMarkerArm, color);
        lines.add(m - t2 * kMarkerArm, m + t2 * kMarkerArm, color);
    }
}

} // namespace render
