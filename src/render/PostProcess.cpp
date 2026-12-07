#include "render/PostProcess.h"

#include "gfx/Mesh.h"
#include "gfx/Shader.h"

#include <algorithm>

namespace render {

namespace {

constexpr int kBlurDownsample = 0; // `uMode` values in blur.frag
constexpr int kBlurUpsample = 1;

glm::vec2 texelSize(const gfx::Framebuffer& fb) {
    return {1.0f / static_cast<float>(fb.width()), 1.0f / static_cast<float>(fb.height())};
}

void bindTexture(int unit, GLuint tex) {
    glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + unit));
    glBindTexture(GL_TEXTURE_2D, tex);
}

} // namespace

bool PostProcess::init(gfx::ShaderLibrary& shaders) {
    brightPass_ = &shaders.create("fullscreen.vert", "bright_pass.frag");
    blur_ = &shaders.create("fullscreen.vert", "blur.frag");
    composite_ = &shaders.create("fullscreen.vert", "composite.frag");
    return brightPass_->valid() && blur_->valid() && composite_->valid();
}

bool PostProcess::resize(int fbWidth, int fbHeight) {
    bool ok = true;
    for (int i = 0; i < kBloomLevels; ++i) {
        const int w = std::max(1, fbWidth >> (i + 1));
        const int h = std::max(1, fbHeight >> (i + 1));
        ok = bloom_[static_cast<size_t>(i)].create(w, h, GL_RGBA16F, false) && ok;
    }
    return ok;
}

int PostProcess::apply(const gfx::Framebuffer& hdr, const Params::Rendering& r, gfx::FullscreenTriangle& fullscreen,
                       int outWidth, int outHeight) {
    if (!brightPass_->valid() || !blur_->valid() || !composite_->valid()) return 0;
    int draws = 0;
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);

    bloom_[0].bind();
    brightPass_->use();
    brightPass_->set("uSource", 0);
    brightPass_->set("uTexel", texelSize(hdr));
    brightPass_->set("uThreshold", r.bloomThreshold);
    brightPass_->set("uKnee", std::max(r.bloomKnee, 1e-3f));
    brightPass_->set("uClamp", r.bloomClamp);
    bindTexture(0, hdr.colorTexture());
    fullscreen.draw();
    ++draws;

    blur_->use();
    blur_->set("uSource", 0);
    blur_->set("uMode", kBlurDownsample);
    for (size_t i = 1; i < bloom_.size(); ++i) {
        bloom_[i].bind();
        blur_->set("uTexel", texelSize(bloom_[i - 1]));
        bindTexture(0, bloom_[i - 1].colorTexture());
        fullscreen.draw();
        ++draws;
    }

    // Walk back up, adding each blurred smaller level onto the next larger one.
    blur_->set("uMode", kBlurUpsample);
    blur_->set("uRadius", r.bloomRadius);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    for (size_t i = bloom_.size() - 1; i-- > 0;) {
        bloom_[i].bind();
        blur_->set("uTexel", texelSize(bloom_[i + 1]));
        bindTexture(0, bloom_[i + 1].colorTexture());
        fullscreen.draw();
        ++draws;
    }
    glDisable(GL_BLEND);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, outWidth, outHeight);
    composite_->use();
    composite_->set("uScene", 0);
    composite_->set("uBloom", 1);
    composite_->set("uBloomStrength", r.bloomStrength / static_cast<float>(kBloomLevels));
    composite_->set("uExposure", r.exposure);
    composite_->set("uVignette", r.vignette);
    // hdr color is GL_LINEAR (Framebuffer::create); upscales cleanly when scene < output.
    bindTexture(0, hdr.colorTexture());
    bindTexture(1, bloom_[0].colorTexture());
    fullscreen.draw();
    ++draws;

    bindTexture(1, 0);
    bindTexture(0, 0);
    return draws;
}

} // namespace render
