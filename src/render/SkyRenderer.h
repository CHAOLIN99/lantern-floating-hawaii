#pragma once

#include "Params.h"
#include "render/RenderContext.h"

#include <glad/gl.h>
#include <glm/glm.hpp>

namespace gfx {
class FullscreenTriangle;
class Shader;
class ShaderLibrary;
} // namespace gfx

namespace render {

// std140 mirror of `uniform SkyBlock` in shaders/common/sky.glsl (field comments live there).
struct SkyBlock {
    glm::vec4 sunDir;
    glm::vec4 sunColor;
    glm::vec4 sunHalo;
    glm::vec4 horizonColor;
    glm::vec4 midColor;
    glm::vec4 topColor;
    glm::vec4 cloudBand;
    glm::vec4 cloudShape;
    glm::vec4 cloudLight;
    glm::vec4 cloudMisc;
};
static_assert(sizeof(SkyBlock) == 10 * sizeof(glm::vec4), "SkyBlock must stay tightly packed vec4s");

// Owns the sky uniform buffer (used by every shader that includes common/sky.glsl) and draws the
// sky as a fullscreen triangle at depth 1.
class SkyRenderer {
public:
    static constexpr GLuint kBinding = 0;

    SkyRenderer() = default;
    ~SkyRenderer();
    SkyRenderer(const SkyRenderer&) = delete;
    SkyRenderer& operator=(const SkyRenderer&) = delete;

    bool init(gfx::ShaderLibrary& shaders);
    // Fills and uploads the SkyBlock for this frame; call before any pass that samples the sky.
    void upload(const Params& params, float time);
    // Returns the number of draw calls issued.
    int draw(const RenderContext& ctx, gfx::FullscreenTriangle& fullscreen);

    // Connects a shader that includes common/sky.glsl to the SkyBlock binding point.
    static void attach(gfx::Shader& shader);
    static glm::vec3 sunDirection(const Params::Scene& scene);
    static SkyBlock makeBlock(const Params& params, float time);

private:
    GLuint ubo_ = 0;
    gfx::Shader* shader_ = nullptr;
};

} // namespace render
