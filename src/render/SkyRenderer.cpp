#include "render/SkyRenderer.h"

#include "gfx/GLCheck.h"
#include "gfx/Mesh.h"
#include "gfx/Shader.h"
#include "render/WaterRenderer.h"

#include <algorithm>
#include <cmath>

namespace render {

SkyRenderer::~SkyRenderer() {
    if (ubo_) glDeleteBuffers(1, &ubo_);
}

bool SkyRenderer::init(gfx::ShaderLibrary& shaders) {
    glGenBuffers(1, &ubo_);
    glBindBuffer(GL_UNIFORM_BUFFER, ubo_);
    GL_CHECK(glBufferData(GL_UNIFORM_BUFFER, sizeof(SkyBlock), nullptr, GL_DYNAMIC_DRAW));
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
    glBindBufferBase(GL_UNIFORM_BUFFER, kBinding, ubo_);

    shader_ = &shaders.create("sky.vert", "sky.frag");
    attach(*shader_);
    return shader_->valid();
}

void SkyRenderer::attach(gfx::Shader& shader) { shader.bindUniformBlock("SkyBlock", kBinding); }

glm::vec3 SkyRenderer::sunDirection(const Params::Scene& scene) {
    const float el = glm::radians(scene.sunElevationDeg);
    const float az = glm::radians(scene.sunAzimuthDeg);
    return {std::sin(az) * std::cos(el), std::sin(el), -std::cos(az) * std::cos(el)};
}

SkyBlock SkyRenderer::makeBlock(const Params& params, float time) {
    const Params::Sky& s = params.sky;
    SkyBlock b{};
    b.sunDir = glm::vec4(sunDirection(params.scene), std::cos(glm::radians(s.sunDiscRadiusDeg)));
    b.sunColor = glm::vec4(s.sunColor, s.sunDiscIntensity);
    b.sunHalo = glm::vec4(s.haloIntensity, s.haloPower, s.glowIntensity, s.glowPower);
    b.horizonColor = glm::vec4(s.horizonColor, s.antiSunHorizon);
    b.midColor = glm::vec4(s.midColor, glm::radians(s.midElevationDeg));
    // smoothstep(mid, top, el) needs top above mid.
    b.topColor = glm::vec4(s.topColor, glm::radians(std::max(s.topElevationDeg, s.midElevationDeg + 0.1f)));
    b.cloudBand = glm::vec4(glm::radians(s.cloudLowDeg), glm::radians(s.cloudHighDeg), glm::radians(s.cloudLowFadeDeg),
                            glm::radians(s.cloudHighFadeDeg));
    b.cloudShape = glm::vec4(s.cloudScale, s.cloudCurvature, s.cloudSoftness, s.cloudSpeed * time);
    b.cloudLight = glm::vec4(s.cloudColor, s.cloudEdgeGlow);
    b.cloudMisc = glm::vec4(s.cloudUnderGlow, s.cloudCoverage, 0.0f, 0.0f);
    return b;
}

void SkyRenderer::upload(const Params& params, float time) {
    const SkyBlock block = makeBlock(params, time);
    glBindBuffer(GL_UNIFORM_BUFFER, ubo_);
    GL_CHECK(glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(SkyBlock), &block));
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

int SkyRenderer::draw(const RenderContext& ctx, gfx::FullscreenTriangle& fullscreen) {
    if (!shader_->valid()) return 0;
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    shader_->use();
    shader_->set("uInvProj", glm::inverse(ctx.proj));
    shader_->set("uInvView", glm::inverse(ctx.view));
    shader_->set("uFarWaterInSky", ctx.params.rendering.farWater ? 1 : 0);
    WaterRenderer::setShadeUniforms(*shader_, ctx);
    fullscreen.draw();
    glDepthMask(GL_TRUE);
    return 1;
}

} // namespace render
