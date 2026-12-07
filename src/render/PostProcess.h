#pragma once

#include "Params.h"
#include "gfx/Framebuffer.h"

#include <array>

namespace gfx {
class FullscreenTriangle;
class Shader;
class ShaderLibrary;
} // namespace gfx

namespace render {

// Bloom (bright pass + 5-level 13-tap downsample / tent upsample chain) followed by exposure,
// vignette, ACES tone mapping, and sRGB encoding into the default framebuffer.
class PostProcess {
public:
    static constexpr int kBloomLevels = 5;

    bool init(gfx::ShaderLibrary& shaders);
    // Sizes the bloom chain for a scene of fbWidth x fbHeight (level 0 is half resolution).
    // Returns false if a bloom target could not be created.
    bool resize(int fbWidth, int fbHeight);
    // Bloom from `hdr` (scene size); tone-map/composite into the default framebuffer at outWidth x
    // outHeight. Returns the number of draw calls issued.
    int apply(const gfx::Framebuffer& hdr, const Params::Rendering& r, gfx::FullscreenTriangle& fullscreen,
              int outWidth, int outHeight);

private:
    std::array<gfx::Framebuffer, kBloomLevels> bloom_;
    gfx::Shader* brightPass_ = nullptr;
    gfx::Shader* blur_ = nullptr;
    gfx::Shader* composite_ = nullptr;
};

} // namespace render
