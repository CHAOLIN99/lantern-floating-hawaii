#pragma once

#include "gfx/Mesh.h"
#include "render/RenderContext.h"

#include <glad/gl.h>
#include <glm/glm.hpp>

#include <vector>

namespace fx {
class LodManager;
}

namespace gfx {
class Shader;
class ShaderLibrary;
} // namespace gfx

namespace render {

// Instanced camera-facing quads for fire (additive), smoke (alpha, back-to-front), and far-tier
// glow billboards (additive). Fire particles are lantern-local and are moved into world space here;
// smoke is already in world meters. Soft-particle depth fade against a copy of the scene depth.
class ParticleRenderer {
public:
    ParticleRenderer() = default;
    ~ParticleRenderer();
    ParticleRenderer(const ParticleRenderer&) = delete;
    ParticleRenderer& operator=(const ParticleRenderer&) = delete;

    bool init(gfx::ShaderLibrary& shaders);
    // Builds and streams this frame's instance data (fire, smoke, far glow). Once per frame.
    void prepare(const RenderContext& ctx, const fx::LodManager& lod);
    // Fire sprites, then one glow halo per flame, additive. Returns the draw-call count.
    int drawFire(const RenderContext& ctx, GLuint sceneDepth);
    // Far-tier glow billboards inside the paper, additive. Pass softDistance < 0 to use the fire
    // soft-particle distance; 0 disables the soft fade (used in the reflection pass).
    int drawFarGlow(const RenderContext& ctx, GLuint sceneDepth, float softDistance = -1.0f);
    // Smoke sprites, alpha-blended back-to-front. Returns the draw-call count.
    int drawSmoke(const RenderContext& ctx, GLuint sceneDepth);

    int fireCount() const { return static_cast<int>(fire_.size()); }
    int smokeCount() const { return static_cast<int>(smoke_.size()); }
    int farGlowCount() const { return static_cast<int>(farGlow_.size()); }
    float prepareMs() const { return prepareMs_; }

private:
    struct Instance {
        glm::vec4 posSize; // xyz: world center, w: diameter (m)
        glm::vec4 misc;    // x: life fraction, y: alpha scale, z: max diameter (m), w: mode (0 fire, 1 smoke, 2 glow)
    };

    void upload(GLuint vbo, const std::vector<Instance>& data);
    int drawInstances(const RenderContext& ctx, GLuint sceneDepth, GLuint vbo, const std::vector<Instance>& data,
                      bool additive, float stretch, float softDistance, float minPixels, float intensity,
                      const glm::vec3& color0, const glm::vec3& color1, const glm::vec3& color2,
                      const glm::vec3& color3, float stop1, float stop2);

    gfx::Mesh quad_;
    GLuint fireVbo_ = 0;
    GLuint smokeVbo_ = 0;
    GLuint glowVbo_ = 0;
    GLuint haloVbo_ = 0;
    GLuint dummyDepth_ = 0; // 1x1 depth when soft fade is off (keeps the sampler valid on Metal)
    std::vector<Instance> fire_;
    std::vector<Instance> smoke_;
    std::vector<Instance> farGlow_;
    std::vector<Instance> halo_;
    std::vector<glm::mat4> lanternModels_;
    gfx::Shader* shader_ = nullptr;
    float prepareMs_ = 0.0f;
};

} // namespace render
