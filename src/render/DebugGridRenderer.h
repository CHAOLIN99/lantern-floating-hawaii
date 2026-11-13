#pragma once

#include "Params.h"
#include "gfx/Mesh.h"
#include "render/RenderContext.h"

namespace gfx {
class Shader;
class ShaderLibrary;
} // namespace gfx

namespace render {

// Line grid on y = 0 with colored axes (X red, Z blue, Y green), faded with distance.
class DebugGridRenderer {
public:
    bool init(gfx::ShaderLibrary& shaders, const Params::Rendering& r);
    int draw(const RenderContext& ctx);

private:
    gfx::Mesh mesh_;
    gfx::Shader* shader_ = nullptr;
};

} // namespace render
