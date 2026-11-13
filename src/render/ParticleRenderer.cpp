#include "render/ParticleRenderer.h"

#include "fx/FireEmitter.h"
#include "fx/ParticleSystem.h"
#include "gfx/GLCheck.h"
#include "gfx/Shader.h"
#include "render/LanternRenderer.h"
#include "sim/LanternSim.h"

#include <chrono>
#include <cstddef>

namespace render {

namespace {

// Upper bound on a sprite enlarged by the minimum-pixel rule, in lantern sizes: it keeps a distant
// lantern's flame no wider than half the lantern.
constexpr float kMaxDiameter = 0.5f;
constexpr float kReferenceHeight = 720.0f; // Params::Fire::minPixels is given for a 720-pixel-high framebuffer

using Clock = std::chrono::steady_clock;

} // namespace

ParticleRenderer::~ParticleRenderer() {
    if (instanceVbo_) glDeleteBuffers(1, &instanceVbo_);
}

bool ParticleRenderer::init(gfx::ShaderLibrary& shaders) {
    const glm::vec2 corners[4] = {{-1.0f, -1.0f}, {1.0f, -1.0f}, {-1.0f, 1.0f}, {1.0f, 1.0f}};
    quad_.create(GL_TRIANGLE_STRIP, corners, sizeof(corners), sizeof(glm::vec2), {{0, 2, GL_FLOAT, GL_FALSE, 0}});
    glGenBuffers(1, &instanceVbo_);
    const auto stride = static_cast<GLsizei>(sizeof(Instance));
    quad_.setInstanceAttribs(instanceVbo_, stride,
                             {{1, 4, GL_FLOAT, GL_FALSE, offsetof(Instance, posSize)},
                              {2, 4, GL_FLOAT, GL_FALSE, offsetof(Instance, misc)}});
    shader_ = &shaders.create("particle.vert", "particle.frag");
    return shader_->valid();
}

void ParticleRenderer::prepare(const RenderContext& ctx) {
    const Clock::time_point start = Clock::now();
    const std::vector<sim::Lantern>& lanterns = ctx.lanterns.lanterns();
    lanternModels_.resize(lanterns.size());
    for (size_t i = 0; i < lanterns.size(); ++i) lanternModels_[i] = lanternModel(lanterns[i]);

    instances_.clear();
    ctx.particles.forEach([&](const fx::Particle& p) {
        if (p.owner < 0 || static_cast<size_t>(p.owner) >= lanterns.size()) return;
        const sim::Lantern& l = lanterns[static_cast<size_t>(p.owner)];
        if (l.seed != p.ownerSeed) return;
        const glm::vec3 world = glm::vec3(lanternModels_[static_cast<size_t>(p.owner)] * glm::vec4(p.pos, 1.0f));
        const float diameter = fx::FireEmitter::diameter(p) * l.size;
        if (diameter <= 0.0f) return;
        instances_.push_back({glm::vec4(world, diameter), glm::vec4(p.age / p.life, l.fade, kMaxDiameter * l.size, 0.0f)});
    });

    glBindBuffer(GL_ARRAY_BUFFER, instanceVbo_);
    const auto bytes = static_cast<GLsizeiptr>(instances_.size() * sizeof(Instance));
    glBufferData(GL_ARRAY_BUFFER, bytes, nullptr, GL_STREAM_DRAW); // orphan last frame's data
    if (bytes > 0) GL_CHECK(glBufferSubData(GL_ARRAY_BUFFER, 0, bytes, instances_.data()));
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    prepareMs_ = std::chrono::duration<float, std::milli>(Clock::now() - start).count();
}

int ParticleRenderer::drawFire(const RenderContext& ctx, GLuint sceneDepth) {
    if (instances_.empty() || !shader_->valid()) return 0;
    const Params::Fire& f = ctx.params.fire;
    const Params::Camera& cam = ctx.params.camera;

    shader_->use();
    shader_->set("uViewProj", ctx.viewProj);
    shader_->set("uCameraRight", glm::vec3(ctx.view[0][0], ctx.view[1][0], ctx.view[2][0]));
    shader_->set("uCameraUp", glm::vec3(ctx.view[0][1], ctx.view[1][1], ctx.view[2][1]));
    shader_->set("uPixelScale", 0.5f * static_cast<float>(ctx.fbHeight) * ctx.proj[1][1]);
    shader_->set("uMinPixels", f.minPixels * static_cast<float>(ctx.fbHeight) / kReferenceHeight);
    shader_->set("uStretch", f.stretch);
    shader_->set("uSceneDepth", 0);
    shader_->set("uViewportSize", glm::vec2(static_cast<float>(ctx.fbWidth), static_cast<float>(ctx.fbHeight)));
    shader_->set("uNear", cam.nearZ);
    shader_->set("uFar", cam.farZ);
    shader_->set("uSoftDistance", f.softDistance);
    shader_->set("uCameraPos", ctx.cameraPos);
    shader_->set("uFogDensity", ctx.params.rendering.fogDensity);
    shader_->set("uColor0", f.color0);
    shader_->set("uColor1", f.color1);
    shader_->set("uColor2", f.color2);
    shader_->set("uColor3", f.color3);
    shader_->set("uStop1", f.stop1);
    shader_->set("uStop2", f.stop2);
    shader_->set("uIntensity", f.intensity);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, sceneDepth);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    quad_.drawInstanced(static_cast<GLsizei>(instances_.size()));
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glBindTexture(GL_TEXTURE_2D, 0);
    return 1;
}

} // namespace render
