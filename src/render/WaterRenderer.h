#pragma once

#include "gfx/Mesh.h"
#include "render/RenderContext.h"

namespace gfx {
class Shader;
class ShaderLibrary;
} // namespace gfx

namespace render {

// Flat water plane at y = 0 that follows the camera, shaded with a Fresnel blend of deep-water
// color and the reflected procedural sky, plus fog toward the horizon.
class WaterRenderer {
public:
    bool init(gfx::ShaderLibrary& shaders);
    int draw(const RenderContext& ctx);

private:
    gfx::Mesh quad_;
    gfx::Shader* shader_ = nullptr;
};

} // namespace render
