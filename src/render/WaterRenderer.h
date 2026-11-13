#pragma once

#include "Params.h"
#include "gfx/Mesh.h"
#include "render/RenderContext.h"
#include "sim/WaveModel.h"

#include <glad/gl.h>

namespace gfx {
class FullscreenTriangle;
class Shader;
class ShaderLibrary;
} // namespace gfx

namespace render {

// Gerstner ocean surface. Owns the WaveBlock uniform buffer (used by every shader that includes
// common/waves.glsl) and a camera-centered grid: a fine inner patch, snapped to its cell size so
// vertices stay fixed in world space, surrounded by nested square rings that share the patch's
// boundary vertices (no T-junctions) and grow geometrically out to the horizon.
class WaterRenderer {
public:
    static constexpr GLuint kWaveBinding = 1;
    static constexpr int kDetailSize = 128;   // Tessendorf slope tile (RG16F)
    static constexpr int kDetailLayers = 48;  // looping animation frames
    static constexpr float kDetailLoopPeriod = 10.0f; // seconds; ω quantized to 2π/T

    WaterRenderer() = default;
    ~WaterRenderer();
    WaterRenderer(const WaterRenderer&) = delete;
    WaterRenderer& operator=(const WaterRenderer&) = delete;

    bool init(gfx::ShaderLibrary& shaders, const Params::Rendering& r);
    // Uploads this frame's wave block; call before any pass that includes common/waves.glsl.
    void uploadWaves(const sim::WaveBlock& block);
    // Rebuilds the grid first if its layout parameters changed. `reflection` is the planar reflection
    // texture (0: sky reflection only). Returns the draw-call count.
    int draw(const RenderContext& ctx, GLuint reflection);
    // Fullscreen far-water fill for rays that hit y = 0 beyond the mesh (ocean realism Step 3).
    // Depth-tested so mesh-covered pixels stay; call immediately after draw().
    int drawFar(const RenderContext& ctx, gfx::FullscreenTriangle& fullscreen);
    // Draws the same grid (same center and vertex shader input) with another program that uses
    // water.vert; the caller has bound `shader` and set its uViewProj.
    void drawSurface(gfx::Shader& shader, const RenderContext& ctx) const;

    // Connects a shader that includes common/waves.glsl to the WaveBlock binding point.
    static void attach(gfx::Shader& shader);
    // Shared water-shade uniforms (deep color, fog, roughness, horizon fog) for sky / far water.
    static void setShadeUniforms(gfx::Shader& shader, const RenderContext& ctx);

    int vertexCount() const { return vertexCount_; }
    int triangleCount() const { return triangleCount_; }
    float detailSlopeVariance() const { return detailSlopeVar_; } // mean ½|s|² of the baked map
    float detailLoopPeriod() const { return kDetailLoopPeriod; }
    int detailLayerCount() const { return kDetailLayers; }

private:
    void buildGrid(const Params::Rendering& r);
    void bakeDetailNormals();
    static glm::vec2 gridCenter(const RenderContext& ctx);

    GLuint ubo_ = 0;
    GLuint noReflection_ = 0; // 1x1 transparent texture
    GLuint detailNormal_ = 0; // 128² × layers RG16F looping slope field (TEXTURE_2D_ARRAY)
    float detailSlopeVar_ = 0.0f;
    gfx::Mesh grid_;
    gfx::Shader* shader_ = nullptr;
    gfx::Shader* farShader_ = nullptr;
    float builtCell_ = 0.0f;
    int builtInner_ = 0;
    float builtStretch_ = 0.0f;
    float builtHalfSize_ = 0.0f;
    int vertexCount_ = 0;
    int triangleCount_ = 0;
};

} // namespace render
