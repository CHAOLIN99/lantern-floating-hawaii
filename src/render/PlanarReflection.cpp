#include "render/PlanarReflection.h"

#include "gfx/GLCheck.h"
#include "gfx/GLPlatform.h"
#include "gfx/Mesh.h"
#include "gfx/Shader.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace render {

namespace {

constexpr int kBlurGaussian = 2; // `uMode` in blur.frag
constexpr float kMinScale = 0.1f;

} // namespace

bool PlanarReflection::init(gfx::ShaderLibrary& shaders) {
    blur_ = &shaders.create("fullscreen.vert", "blur.frag");
    return blur_->valid();
}

RenderContext PlanarReflection::begin(const RenderContext& ctx) {
    const Params::Reflection& p = ctx.params.reflection;
    const float scale = std::clamp(p.resolutionScale, kMinScale, 1.0f);
    const int w = std::max(1, static_cast<int>(std::lround(static_cast<float>(ctx.fbWidth) * scale)));
    const int h = std::max(1, static_cast<int>(std::lround(static_cast<float>(ctx.fbHeight) * scale)));
    if (!target_.matches(w, h) || !blurTemp_.matches(w, h)) {
        target_.create(w, h, GL_RGBA16F, true);
        blurTemp_.create(w, h, GL_RGBA16F, false);
    }

    target_.bind();
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glDepthMask(GL_TRUE);
    GL_CHECK(glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT));
    glDepthFunc(GL_LESS);
    if (gfx::clipDistanceAvailable()) glEnable(GL_CLIP_DISTANCE0);
    glFrontFace(GL_CW); // the mirror flips the winding of every triangle

    RenderContext m = ctx;
    m.view = ctx.view * glm::scale(glm::mat4(1.0f), glm::vec3(1.0f, -1.0f, 1.0f));
    m.viewProj = ctx.proj * m.view;
    m.cameraPos = glm::vec3(ctx.cameraPos.x, -ctx.cameraPos.y, ctx.cameraPos.z);
    m.clipPlane = glm::vec4(0.0f, 1.0f, 0.0f, std::max(p.clipOffset, 0.0f));
    m.mirrored = true;
    m.fbWidth = w;
    m.fbHeight = h;
    return m;
}

int PlanarReflection::end(const Params::Reflection& p, gfx::FullscreenTriangle& fullscreen) {
    if (gfx::clipDistanceAvailable()) glDisable(GL_CLIP_DISTANCE0);
    glFrontFace(GL_CCW);

    int draws = 0;
    const bool doBlur = blur_->valid() && (p.blurH > 0.0f || p.blurV > 0.0f);
    if (doBlur) {
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        const glm::vec2 texel(1.0f / static_cast<float>(target_.width()),
                              1.0f / static_cast<float>(target_.height()));
        blur_->use();
        blur_->set("uSource", 0);
        blur_->set("uMode", kBlurGaussian);
        blur_->set("uTexel", texel);
        glActiveTexture(GL_TEXTURE0);

        blurTemp_.bind();
        blur_->set("uAxis", glm::vec2(1.0f, 0.0f));
        blur_->set("uRadius", std::max(p.blurH, 0.0f));
        glBindTexture(GL_TEXTURE_2D, target_.colorTexture());
        fullscreen.draw();

        target_.bind();
        blur_->set("uAxis", glm::vec2(0.0f, 1.0f));
        blur_->set("uRadius", std::max(p.blurV, 0.0f));
        glBindTexture(GL_TEXTURE_2D, blurTemp_.colorTexture());
        fullscreen.draw();
        draws = 2;
    }

    // Mip chain so the water can soft-blur far / rough planar streaks with textureLod.
    glBindTexture(GL_TEXTURE_2D, target_.colorTexture());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glBindTexture(GL_TEXTURE_2D, 0);
    return draws;
}

} // namespace render
