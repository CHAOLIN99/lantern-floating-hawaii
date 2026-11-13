#include "render/LightManager.h"

#include "gfx/GLCheck.h"
#include "gfx/Shader.h"
#include "render/LanternRenderer.h"
#include "sim/LanternSim.h"

#include <algorithm>
#include <cmath>

namespace render {

namespace {

constexpr float kMinBand = 1e-3f; // m

float smoothstep01(float x) {
    const float t = std::clamp(x, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

glm::vec3 lightPosition(const sim::Lantern& l, float height) {
    return glm::vec3(lanternModel(l) * glm::vec4(0.0f, height, 0.0f, 1.0f));
}

} // namespace

LightManager::~LightManager() {
    if (ubo_) glDeleteBuffers(1, &ubo_);
}

void LightManager::init() {
    glGenBuffers(1, &ubo_);
    glBindBuffer(GL_UNIFORM_BUFFER, ubo_);
    GL_CHECK(glBufferData(GL_UNIFORM_BUFFER, sizeof(LightBlock), nullptr, GL_DYNAMIC_DRAW));
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
    glBindBufferBase(GL_UNIFORM_BUFFER, kBinding, ubo_);
}

void LightManager::attach(gfx::Shader& shader) { shader.bindUniformBlock("LightBlock", kBinding); }

void LightManager::update(const RenderContext& ctx) {
    const Params::Lights& p = ctx.params.lights;
    const std::vector<sim::Lantern>& lanterns = ctx.lanterns.lanterns();
    const int maxLights = std::clamp(p.count, 0, LightBlock::kMaxLights);

    // Lanterns more than one light radius behind the camera cannot light anything in view.
    glm::vec2 forward(-ctx.view[0][2], -ctx.view[2][2]);
    const float fl = glm::length(forward);
    forward = fl > 1e-4f ? forward / fl : glm::vec2(0.0f, -1.0f);

    candidates_.clear();
    for (size_t i = 0; i < lanterns.size(); ++i) {
        const sim::Lantern& l = lanterns[i];
        if (l.fade <= 0.0f) continue;
        const glm::vec3 d = lightPosition(l, p.height) - ctx.cameraPos;
        if (glm::dot(glm::vec2(d.x, d.z), forward) < -p.radius) continue;
        candidates_.emplace_back(glm::length(d), static_cast<uint32_t>(i));
    }

    const size_t chosen = std::min(static_cast<size_t>(maxLights), candidates_.size());
    float cutoff = 0.0f;
    if (candidates_.size() > chosen) {
        std::nth_element(candidates_.begin(), candidates_.begin() + static_cast<std::ptrdiff_t>(chosen),
                         candidates_.end());
        cutoff = candidates_[chosen].first;
    }
    std::sort(candidates_.begin(), candidates_.begin() + static_cast<std::ptrdiff_t>(chosen));

    stats_ = LightStats{};
    stats_.candidates = static_cast<int>(candidates_.size());
    stats_.cutoff = cutoff;
    stats_.minFlicker = chosen > 0 ? 1e9f : 0.0f;
    const float band = std::max(p.selectBand, kMinBand);
    const float coreRadius = std::max(p.coreRadius, 0.0f);
    block_ = LightBlock{};
    for (size_t k = 0; k < chosen; ++k) {
        const auto [dist, index] = candidates_[k];
        const sim::Lantern& l = lanterns[index];
        const float weight = cutoff > 0.0f ? smoothstep01((cutoff - dist) / band) : 1.0f;
        const float glow = lanternGlow(l, ctx.params.lanternLook);
        const float intensity = p.intensity * glow * l.fade * weight;
        block_.posRadius[k] = glm::vec4(lightPosition(l, p.height), p.radius);
        block_.colorIntensity[k] = glm::vec4(p.color, intensity);

        stats_.weightSum += weight;
        stats_.meanIntensity += intensity;
        stats_.minFlicker = std::min(stats_.minFlicker, glow);
        stats_.maxFlicker = std::max(stats_.maxFlicker, glow);
    }
    stats_.active = static_cast<int>(chosen);
    if (chosen > 0) {
        stats_.nearest = candidates_.front().first;
        stats_.farthest = candidates_[chosen - 1].first;
        stats_.meanIntensity /= static_cast<float>(chosen);
    }
    block_.info = glm::vec4(static_cast<float>(chosen), coreRadius * coreRadius, 0.0f, 0.0f);

    glBindBuffer(GL_UNIFORM_BUFFER, ubo_);
    GL_CHECK(glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(LightBlock), &block_));
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

} // namespace render
