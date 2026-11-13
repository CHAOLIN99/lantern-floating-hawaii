#pragma once

#include "gfx/Mesh.h"
#include "render/RenderContext.h"

#include <glad/gl.h>
#include <glm/glm.hpp>

#include <vector>

namespace gfx {
class Shader;
class ShaderLibrary;
} // namespace gfx

namespace render {

// Draws the CPU particles (§6.1) as instanced camera-facing quads: soft round sprites with a
// soft-particle fade against a copy of the scene depth. Fire particles are lantern-local and are
// moved into world space here with their lantern's current transform; they blend additively.
class ParticleRenderer {
public:
    ParticleRenderer() = default;
    ~ParticleRenderer();
    ParticleRenderer(const ParticleRenderer&) = delete;
    ParticleRenderer& operator=(const ParticleRenderer&) = delete;

    bool init(gfx::ShaderLibrary& shaders);
    // Builds and streams this frame's instance data. Once per frame.
    void prepare(const RenderContext& ctx);
    // Fire sprites, additive, depth test on, no depth write. Returns the draw-call count.
    int drawFire(const RenderContext& ctx, GLuint sceneDepth);

    int instanceCount() const { return static_cast<int>(instances_.size()); }
    float prepareMs() const { return prepareMs_; }

private:
    struct Instance {
        glm::vec4 posSize; // xyz: world center, w: diameter (m)
        glm::vec4 misc;    // x: life fraction, y: alpha scale, z: max diameter (m), w: unused
    };

    gfx::Mesh quad_;
    GLuint instanceVbo_ = 0;
    std::vector<Instance> instances_;
    std::vector<glm::mat4> lanternModels_; // per lantern, this frame
    gfx::Shader* shader_ = nullptr;
    float prepareMs_ = 0.0f;
};

} // namespace render
