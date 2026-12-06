#include "render/ParticleRenderer.h"

#include "fx/FireEmitter.h"
#include "fx/LodManager.h"
#include "fx/ParticleSystem.h"
#include "fx/SmokeEmitter.h"
#include "gfx/GLCheck.h"
#include "gfx/Shader.h"
#include "render/LanternRenderer.h"
#include "sim/LanternShape.h"
#include "sim/LanternSim.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>

namespace render {

namespace {

constexpr float kMaxFireDiameter = 0.7f; // lantern sizes (near-tier teardrop sprites can peak ~0.3)
constexpr float kReferenceHeight = 720.0f;
constexpr float kModeFire = 0.0f;
constexpr float kModeSmoke = 1.0f;
constexpr float kModeGlow = 2.0f;

using Clock = std::chrono::steady_clock;

namespace shape = sim::lantern_shape;

} // namespace

ParticleRenderer::~ParticleRenderer() {
    if (fireVbo_) glDeleteBuffers(1, &fireVbo_);
    if (smokeVbo_) glDeleteBuffers(1, &smokeVbo_);
    if (glowVbo_) glDeleteBuffers(1, &glowVbo_);
    if (haloVbo_) glDeleteBuffers(1, &haloVbo_);
    if (dummyDepth_) glDeleteTextures(1, &dummyDepth_);
}

bool ParticleRenderer::init(gfx::ShaderLibrary& shaders) {
    const glm::vec2 corners[4] = {{-1.0f, -1.0f}, {1.0f, -1.0f}, {-1.0f, 1.0f}, {1.0f, 1.0f}};
    quad_.create(GL_TRIANGLE_STRIP, corners, sizeof(corners), sizeof(glm::vec2), {{0, 2, GL_FLOAT, GL_FALSE, 0}});
    glGenBuffers(1, &fireVbo_);
    glGenBuffers(1, &smokeVbo_);
    glGenBuffers(1, &glowVbo_);
    glGenBuffers(1, &haloVbo_);
    glGenTextures(1, &dummyDepth_);
    glBindTexture(GL_TEXTURE_2D, dummyDepth_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    const GLuint farDepth = 0xFFFFFFFFu; // 1.0 (far); GL ES 3.0 takes DEPTH_COMPONENT24 only as UNSIGNED_INT
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, 1, 1, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, &farDepth);
    glBindTexture(GL_TEXTURE_2D, 0);
    // Instance attribs are rebound per draw onto the shared quad VAO.
    shader_ = &shaders.create("particle.vert", "particle.frag");
    return shader_->valid();
}

void ParticleRenderer::upload(GLuint vbo, const std::vector<Instance>& data) {
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    const auto bytes = static_cast<GLsizeiptr>(data.size() * sizeof(Instance));
    glBufferData(GL_ARRAY_BUFFER, bytes, nullptr, GL_STREAM_DRAW);
    if (bytes > 0) GL_CHECK(glBufferSubData(GL_ARRAY_BUFFER, 0, bytes, data.data()));
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void ParticleRenderer::prepare(const RenderContext& ctx, const fx::LodManager& lod) {
    const Clock::time_point start = Clock::now();
    const std::vector<sim::Lantern>& lanterns = ctx.lanterns.lanterns();
    lanternModels_.resize(lanterns.size());
    for (size_t i = 0; i < lanterns.size(); ++i) lanternModels_[i] = sim::lanternModel(lanterns[i]);

    fire_.clear();
    smoke_.clear();
    farGlow_.clear();
    halo_.clear();

    ctx.particles.forEach([&](const fx::Particle& p) {
        if (p.type == fx::ParticleType::Fire) {
            if (p.owner < 0 || static_cast<size_t>(p.owner) >= lanterns.size()) return;
            const sim::Lantern& l = lanterns[static_cast<size_t>(p.owner)];
            if (l.seed != p.ownerSeed) return;
            const glm::vec3 world = glm::vec3(lanternModels_[static_cast<size_t>(p.owner)] * glm::vec4(p.pos, 1.0f));
            const float diameter = fx::FireEmitter::diameter(p) * l.size;
            if (diameter <= 0.0f) return;
            fire_.push_back({glm::vec4(world, diameter),
                             glm::vec4(p.age / p.life, l.fade, kMaxFireDiameter * l.size, kModeFire)});
        } else if (p.type == fx::ParticleType::Smoke) {
            const float diameter = fx::SmokeEmitter::diameter(p);
            if (diameter <= 0.0f) return;
            float alphaScale = fx::SmokeEmitter::alpha(p);
            if (p.owner >= 0 && static_cast<size_t>(p.owner) < lanterns.size() &&
                lanterns[static_cast<size_t>(p.owner)].seed == p.ownerSeed) {
                alphaScale *= lanterns[static_cast<size_t>(p.owner)].fade;
            }
            // Sort key packed later; store camera distance in unused max-diameter for sorting.
            const glm::vec3 d = p.pos - ctx.cameraPos;
            const float dist2 = glm::dot(d, d);
            smoke_.push_back(
                {glm::vec4(p.pos, diameter), glm::vec4(p.age / p.life, alphaScale, dist2, kModeSmoke)});
        }
    });

    // Smoke: back to front (largest distance first).
    std::sort(smoke_.begin(), smoke_.end(),
              [](const Instance& a, const Instance& b) { return a.misc.z > b.misc.z; });
    for (Instance& s : smoke_) s.misc.z = 2.0f; // max diameter (m) a distant smoke sprite may grow to under the min-pixel rule

    // Far-tier glow billboards at the candle height inside each far-weighted lantern, and a halo
    // around the flame of each lantern that still has particle fire (the rest of its weight).
    const Params::Lod& lodP = ctx.params.lod;
    const Params::Fire& fireP = ctx.params.fire;
    for (size_t i = 0; i < lanterns.size(); ++i) {
        const sim::Lantern& l = lanterns[i];
        if (l.fade <= 0.0f) continue;
        const float farW = lod.farWeight(static_cast<int>(i));
        const float glow = lanternGlow(l, ctx.params.lanternLook) * l.fade;
        if (farW > 1e-4f) {
            const glm::vec3 world =
                glm::vec3(lanternModels_[i] * glm::vec4(0.0f, shape::kCandleHeight, 0.0f, 1.0f));
            const float diameter = lodP.farGlowSize * l.size;
            farGlow_.push_back(
                {glm::vec4(world, diameter), glm::vec4(0.15f, glow * farW, diameter * 2.0f, kModeGlow)});
        }
        const float fireW = 1.0f - farW;
        if (fireP.enabled && fireW > 1e-4f && fireP.haloSize > 0.0f) {
            const glm::vec3 world = glm::vec3(lanternModels_[i] *
                                              glm::vec4(0.0f, shape::kCandleHeight + fireP.haloLift, 0.0f, 1.0f));
            const float diameter = fireP.haloSize * l.size;
            halo_.push_back({glm::vec4(world, diameter), glm::vec4(0.15f, glow * fireW, diameter, kModeGlow)});
        }
    }

    upload(fireVbo_, fire_);
    upload(smokeVbo_, smoke_);
    upload(glowVbo_, farGlow_);
    upload(haloVbo_, halo_);
    prepareMs_ = std::chrono::duration<float, std::milli>(Clock::now() - start).count();
}

int ParticleRenderer::drawInstances(const RenderContext& ctx, GLuint sceneDepth, GLuint vbo,
                                    const std::vector<Instance>& data, bool additive, float stretch,
                                    float softDistance, float minPixels, float intensity,
                                    const glm::vec3& color0, const glm::vec3& color1, const glm::vec3& color2,
                                    const glm::vec3& color3, float stop1, float stop2) {
    if (data.empty() || !shader_->valid()) return 0;
    const Params::Camera& cam = ctx.params.camera;
    const auto stride = static_cast<GLsizei>(sizeof(Instance));
    quad_.setInstanceAttribs(vbo, stride,
                             {{1, 4, GL_FLOAT, GL_FALSE, offsetof(Instance, posSize)},
                              {2, 4, GL_FLOAT, GL_FALSE, offsetof(Instance, misc)}});

    shader_->use();
    shader_->set("uViewProj", ctx.viewProj);
    shader_->set("uClipPlane", ctx.clipPlane);
    shader_->set("uCameraRight", glm::vec3(ctx.view[0][0], ctx.view[1][0], ctx.view[2][0]));
    shader_->set("uCameraUp", glm::vec3(ctx.view[0][1], ctx.view[1][1], ctx.view[2][1]));
    shader_->set("uPixelScale", 0.5f * static_cast<float>(ctx.fbHeight) * ctx.proj[1][1]);
    shader_->set("uMinPixels", minPixels * static_cast<float>(ctx.fbHeight) / kReferenceHeight);
    shader_->set("uStretch", stretch);
    shader_->set("uSceneDepth", 0);
    shader_->set("uViewportSize", glm::vec2(static_cast<float>(ctx.fbWidth), static_cast<float>(ctx.fbHeight)));
    shader_->set("uNear", cam.nearZ);
    shader_->set("uFar", cam.farZ);
    shader_->set("uSoftDistance", softDistance);
    shader_->set("uCameraPos", ctx.cameraPos);
    shader_->set("uFogDensity", ctx.params.rendering.fogDensity);
    shader_->set("uColor0", color0);
    shader_->set("uColor1", color1);
    shader_->set("uColor2", color2);
    shader_->set("uColor3", color3);
    shader_->set("uStop1", stop1);
    shader_->set("uStop2", stop2);
    shader_->set("uIntensity", intensity);
    shader_->set("uSmokeColor", ctx.params.smoke.color);
    shader_->set("uSmokeMaxAlpha", ctx.params.smoke.maxAlpha);
    shader_->set("uGlowColor", ctx.params.lod.farGlowColor);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, sceneDepth != 0 ? sceneDepth : dummyDepth_);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    if (additive) {
        glBlendFunc(GL_ONE, GL_ONE);
    } else {
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
    quad_.drawInstanced(static_cast<GLsizei>(data.size()));
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glBindTexture(GL_TEXTURE_2D, 0);
    return 1;
}

int ParticleRenderer::drawFire(const RenderContext& ctx, GLuint sceneDepth) {
    const Params::Fire& f = ctx.params.fire;
    const glm::vec3& halo = ctx.params.lod.farGlowColor;
    return drawInstances(ctx, sceneDepth, fireVbo_, fire_, true, f.stretch, f.softDistance, f.minPixels,
                         f.intensity, f.color0, f.color1, f.color2, f.color3, f.stop1, f.stop2) +
           drawInstances(ctx, sceneDepth, haloVbo_, halo_, true, 1.0f, f.softDistance, f.minPixels, f.haloIntensity,
                         halo, halo, halo, halo, 0.3f, 0.65f);
}

int ParticleRenderer::drawFarGlow(const RenderContext& ctx, GLuint sceneDepth, float softDistance) {
    const Params::Lod& lod = ctx.params.lod;
    const Params::Fire& f = ctx.params.fire;
    const float soft = softDistance < 0.0f ? f.softDistance : softDistance;
    return drawInstances(ctx, sceneDepth, glowVbo_, farGlow_, true, 1.0f, soft, f.minPixels,
                         lod.farGlowIntensity, lod.farGlowColor, lod.farGlowColor, lod.farGlowColor,
                         lod.farGlowColor, 0.3f, 0.65f);
}

int ParticleRenderer::drawSmoke(const RenderContext& ctx, GLuint sceneDepth) {
    const Params::Smoke& s = ctx.params.smoke;
    return drawInstances(ctx, sceneDepth, smokeVbo_, smoke_, false, s.stretch, s.softDistance, s.minPixels, 1.0f,
                         s.color, s.color, s.color, s.color, 0.3f, 0.65f);
}

} // namespace render
