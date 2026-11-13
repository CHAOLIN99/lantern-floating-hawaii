#include "render/WaterRenderer.h"

#include "gfx/Shader.h"
#include "render/SkyRenderer.h"

#include <cmath>
#include <cstdint>

namespace render {

bool WaterRenderer::init(gfx::ShaderLibrary& shaders) {
    const glm::vec2 corners[4] = {{-1.0f, -1.0f}, {1.0f, -1.0f}, {1.0f, 1.0f}, {-1.0f, 1.0f}};
    const uint32_t indices[6] = {0, 1, 2, 0, 2, 3};
    quad_.create(GL_TRIANGLES, corners, sizeof(corners), sizeof(glm::vec2), {{0, 2, GL_FLOAT, GL_FALSE, 0}},
                 indices, 6);

    shader_ = &shaders.create("water.vert", "water.frag");
    SkyRenderer::attach(*shader_);
    return shader_->valid();
}

int WaterRenderer::draw(const RenderContext& ctx) {
    if (!shader_->valid()) return 0;
    const Params::Rendering& r = ctx.params.rendering;
    const glm::vec2 center(std::floor(ctx.cameraPos.x), std::floor(ctx.cameraPos.z));

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    shader_->use();
    shader_->set("uViewProj", ctx.viewProj);
    shader_->set("uCenter", center);
    shader_->set("uHalfSize", r.waterHalfSize);
    shader_->set("uCameraPos", ctx.cameraPos);
    shader_->set("uDeepColor", r.waterDeepColor);
    shader_->set("uF0", r.fresnelF0);
    shader_->set("uFogDensity", r.fogDensity);
    shader_->set("uReflectionSunScale", r.reflectionSunScale);
    quad_.draw();
    return 1;
}

} // namespace render
