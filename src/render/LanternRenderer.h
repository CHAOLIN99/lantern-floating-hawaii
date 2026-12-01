#pragma once

#include "gfx/Mesh.h"
#include "render/RenderContext.h"

#include <glad/gl.h>
#include <glm/glm.hpp>

#include <cstdint>
#include <utility>
#include <vector>

namespace gfx {
class Shader;
class ShaderLibrary;
} // namespace gfx

namespace sim {
struct Lantern;
}

namespace render {

class DebugLines;

// The lantern's paper glow: its smoothed flicker times a fixed per-lantern variation. The paper, its
// reflection, and its point light all use this value, so they flicker together.
float lanternGlow(const sim::Lantern& l, const Params::LanternLook& look);

// Procedural paper lanterns, all drawn with instancing from one unit-size mesh: a flat
// wooden float, a frame of 12 thin beams, and 4 paper side panels wrapped around the outside of the
// frame, so the beams only show as a faint shadow through the paper, and a twine cord tied around the
// paper's bottom, with flowers heaped on the board beside it. Paper is alpha-blended, with the
// lanterns sorted back to front, in two passes around the fire: first every lantern's far walls
// (seen from inside; they write depth), then the candle flames, then the near walls. That way a
// flame sits between its lantern's walls and shows through one layer of paper, not two.
class LanternRenderer {
public:
    enum class PaperSide { Far, Near };

    LanternRenderer() = default;
    ~LanternRenderer();
    LanternRenderer(const LanternRenderer&) = delete;
    LanternRenderer& operator=(const LanternRenderer&) = delete;

    bool init(gfx::ShaderLibrary& shaders);
    // Sorts the visible lanterns back to front and streams their instance data. Once per frame.
    void prepare(const RenderContext& ctx);
    // Floats and frames, opaque (without the cord and flowers in the reflection pass). Returns the
    // draw-call count.
    int drawSolid(const RenderContext& ctx);
    // Paper panels on one side, alpha-blended, after the opaque scene. Returns the draw-call count.
    int drawPaper(const RenderContext& ctx, PaperSide side);
    // Collision circles on the water (green; red while overlapping another lantern).
    void addCollisionCircles(const RenderContext& ctx, DebugLines& lines) const;

    int instanceCount() const { return static_cast<int>(instances_.size()); }

private:
    struct Instance {
        glm::mat4 model;    // translation * tilt * yaw * uniform scale by the lantern size
        glm::vec4 tintGlow; // rgb: paper tint, w: per-lantern glow multiplier
        glm::vec4 misc;     // x: fade (presence), y: random value in [0, 1), zw: unused
    };

    void buildMeshes();
    void setUniforms(const RenderContext& ctx, bool ditherFade);

    gfx::Mesh solid_;
    GLsizei solidCoreCount_ = 0; // indices of the float, frame and candle (before the cord and flowers)
    gfx::Mesh paper_;
    GLuint instanceVbo_ = 0;
    std::vector<Instance> instances_;
    std::vector<std::pair<float, uint32_t>> order_; // (squared camera distance, lantern index)
    gfx::Shader* shader_ = nullptr;
};

} // namespace render
