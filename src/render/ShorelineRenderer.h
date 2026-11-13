#pragma once

#include "Params.h"
#include "gfx/Mesh.h"
#include "render/RenderContext.h"

#include <glm/glm.hpp>

namespace gfx {
class Shader;
class ShaderLibrary;
} // namespace gfx

namespace render {

// Procedural low-poly ridge along an arc on the right side of the view (seen from the origin),
// plus warm point-sprite city lights scattered along its waterline.
class ShorelineRenderer {
public:
    bool init(gfx::ShaderLibrary& shaders, const Params::Shore& shore);
    // Opaque silhouette. Rebuilds the meshes first if the layout parameters changed.
    int drawRidge(const RenderContext& ctx);
    // Additive sprites; draw after the opaque scene with depth testing on.
    int drawLights(const RenderContext& ctx);

private:
    struct RidgeSample {
        glm::vec3 radial; // unit horizontal direction from the origin
        float distance;   // crest distance from the origin, m
        float height;     // crest height above the water, m
    };

    void build(const Params::Shore& shore);
    void buildRidge(const Params::Shore& shore);
    void buildLights(const Params::Shore& shore);
    static RidgeSample sampleRidge(const Params::Shore& shore, float s);
    static bool sameLayout(const Params::Shore& a, const Params::Shore& b);

    gfx::Mesh ridge_;
    gfx::Mesh lights_;
    gfx::Shader* ridgeShader_ = nullptr;
    gfx::Shader* lightShader_ = nullptr;
    Params::Shore built_;
};

} // namespace render
