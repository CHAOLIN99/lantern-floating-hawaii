#pragma once

#include "Params.h"
#include "gfx/Framebuffer.h"
#include "render/RenderContext.h"

#include <glad/gl.h>

namespace gfx {
class FullscreenTriangle;
class Shader;
class ShaderLibrary;
} // namespace gfx

namespace render {

// Planar reflection target (§7.3): the caller draws the scene above the water between begin() and
// end() with the mirrored context that begin() returns (view mirrored about y = 0, clip plane on,
// clockwise front faces). The target is cleared to transparent black, so its alpha is the coverage
// by reflected objects and its color is premultiplied; the water shows the analytic sky where it is
// uncovered. end() blurs the target with a separable Gaussian (wider vertically by default).
class PlanarReflection {
public:
    bool init(gfx::ShaderLibrary& shaders);
    // Resizes the targets if needed, binds and clears the reflection target, sets the GL state.
    RenderContext begin(const RenderContext& ctx);
    // Restores the GL state and blurs. Returns the draw-call count of the blur.
    int end(const Params::Reflection& p, gfx::FullscreenTriangle& fullscreen);

    // Blurred reflection (premultiplied rgb, coverage in alpha).
    GLuint texture() const { return target_.colorTexture(); }
    int width() const { return target_.width(); }
    int height() const { return target_.height(); }

private:
    gfx::Framebuffer target_; // color + depth, mirrored scene
    gfx::Framebuffer blurTemp_;
    gfx::Shader* blur_ = nullptr;
};

} // namespace render
