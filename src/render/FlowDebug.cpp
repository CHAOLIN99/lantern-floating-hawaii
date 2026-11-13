#include "render/FlowDebug.h"

#include "gfx/GLCheck.h"
#include "gfx/Shader.h"
#include "render/WaterRenderer.h"
#include "sim/FlowField.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace render {

namespace {

constexpr int kArrowVertices = 16;   // ARROW_VERTICES in flow_arrows.vert
constexpr int kMaxArrowsPerRow = 201;
constexpr float kGridAhead = 0.6f;   // grid center this fraction of the extent ahead of the camera
constexpr float kCheckRadius = 300.0f; // m around the camera for the check points

} // namespace

FlowDebug::~FlowDebug() {
    if (pointTex_) glDeleteTextures(1, &pointTex_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
}

bool FlowDebug::init(gfx::ShaderLibrary& shaders) {
    glGenVertexArrays(1, &vao_);
    if (!target_.create(kCheckPoints, 1, GL_RGBA32F, false)) return false;
    glGenTextures(1, &pointTex_);
    glBindTexture(GL_TEXTURE_2D, pointTex_);
    GL_CHECK(glTexImage2D(GL_TEXTURE_2D, 0, GL_RG32F, kCheckPoints, 1, 0, GL_RG, GL_FLOAT, nullptr));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    arrowShader_ = &shaders.create("flow_arrows.vert", "debug_lines.frag");
    WaterRenderer::attach(*arrowShader_);
    checkShader_ = &shaders.create("fullscreen.vert", "flow_check.frag");
    return arrowShader_->valid() && checkShader_->valid();
}

void FlowDebug::setFlowUniforms(gfx::Shader& shader, const sim::FlowField& flow, float t) {
    shader.set("uFlowUniform", flow.uniformVelocity());
    shader.set("uFlowFrequency", flow.frequency());
    shader.set("uFlowCurlScale", flow.curlScale());
    shader.set("uFlowTime", flow.timeCoord(t));
    shader.set("uFlowSeed", static_cast<int>(flow.seed()));
}

int FlowDebug::drawArrows(const RenderContext& ctx) {
    arrowCount_ = 0;
    if (!arrowShader_->valid()) return 0;
    const Params::Flow& p = ctx.params.flow;
    const float spacing = std::max(p.arrowSpacing, 0.1f);
    const int perRow = std::clamp(2 * static_cast<int>(p.arrowExtent / spacing) + 1, 1, kMaxArrowsPerRow);

    // Center the grid a little ahead of the camera, snapped to the spacing so arrows don't swim.
    const glm::vec3 forward = -glm::vec3(glm::inverse(ctx.view)[2]);
    glm::vec2 heading(forward.x, forward.z);
    heading = glm::length(heading) > 1e-4f ? glm::normalize(heading) : glm::vec2(0.0f);
    const glm::vec2 center = glm::vec2(ctx.cameraPos.x, ctx.cameraPos.z) + heading * (kGridAhead * p.arrowExtent);
    const glm::vec2 origin = glm::round(center / spacing) * spacing - spacing * 0.5f * static_cast<float>(perRow - 1);

    arrowShader_->use();
    arrowShader_->set("uViewProj", ctx.viewProj);
    arrowShader_->set("uCameraPos", ctx.cameraPos);
    arrowShader_->set("uFadeDistance", p.arrowFadeDistance);
    arrowShader_->set("uArrowOrigin", origin);
    arrowShader_->set("uArrowSpacing", spacing);
    arrowShader_->set("uArrowsPerRow", perRow);
    arrowShader_->set("uArrowSeconds", p.arrowSeconds);
    arrowShader_->set("uArrowSpeedScale",
                      std::max(glm::length(ctx.flow.uniformVelocity()) + 2.0f * p.curlStrength, 1e-3f));
    setFlowUniforms(*arrowShader_, ctx.flow, ctx.time);

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindVertexArray(vao_);
    arrowCount_ = perRow * perRow;
    GL_CHECK(glDrawArrays(GL_LINES, 0, arrowCount_ * kArrowVertices));
    glBindVertexArray(0);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    return 1;
}

void FlowDebug::runCheck(const RenderContext& ctx, const gfx::Framebuffer& scene) {
    if (!pending_) return;
    pending_ = false;
    ++runs_;

    std::mt19937 rng(0xf10eu + runs_);
    std::uniform_real_distribution<float> offset(-kCheckRadius, kCheckRadius);
    const glm::vec2 cam(ctx.cameraPos.x, ctx.cameraPos.z);
    std::vector<glm::vec2> points(kCheckPoints);
    for (glm::vec2& q : points) q = cam + glm::vec2(offset(rng), offset(rng));

    result_ = FlowCheckResult{};
    if (!checkShader_->valid()) return;

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, pointTex_);
    GL_CHECK(glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, kCheckPoints, 1, GL_RG, GL_FLOAT, points.data()));

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    target_.bind();
    checkShader_->use();
    checkShader_->set("uPoints", 0);
    setFlowUniforms(*checkShader_, ctx.flow, ctx.time);
    glBindVertexArray(vao_);
    GL_CHECK(glDrawArrays(GL_TRIANGLES, 0, 3));
    glBindVertexArray(0);

    std::vector<glm::vec4> gpu(static_cast<size_t>(kCheckPoints));
    GL_CHECK(glReadPixels(0, 0, kCheckPoints, 1, GL_RGBA, GL_FLOAT, gpu.data()));
    glBindTexture(GL_TEXTURE_2D, 0);
    scene.bind();
    glEnable(GL_DEPTH_TEST);

    result_.valid = true;
    result_.time = ctx.time;
    result_.points = kCheckPoints;
    for (size_t i = 0; i < points.size(); ++i) {
        const glm::vec2 cpu = ctx.flow.velocity(points[i], ctx.time);
        result_.maxError = std::max(result_.maxError, glm::length(cpu - glm::vec2(gpu[i])));
        result_.maxSpeed = std::max(result_.maxSpeed, glm::length(cpu));
    }
}

} // namespace render
