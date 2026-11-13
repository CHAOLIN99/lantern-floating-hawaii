#pragma once

#include "render/RenderContext.h"

#include <glad/gl.h>
#include <glm/glm.hpp>

#include <vector>

namespace gfx {
class Shader;
class ShaderLibrary;
} // namespace gfx

namespace render {

// A batch of colored world-space line segments rebuilt every frame (markers, later flow arrows).
// Drawn with depth test on and depth writes off, in linear HDR color.
class DebugLines {
public:
    DebugLines() = default;
    ~DebugLines();
    DebugLines(const DebugLines&) = delete;
    DebugLines& operator=(const DebugLines&) = delete;

    bool init(gfx::ShaderLibrary& shaders);
    void clear() { verts_.clear(); }
    void add(const glm::vec3& a, const glm::vec3& b, const glm::vec3& color);
    bool empty() const { return verts_.empty(); }
    // Lines fade out with distance from the camera, reaching 0 at `fadeDistance`. Returns the draw-call count.
    int draw(const RenderContext& ctx, float fadeDistance);

private:
    struct Vertex {
        glm::vec3 pos;
        glm::vec3 color;
    };

    std::vector<Vertex> verts_;
    GLuint vao_ = 0;
    GLuint vbo_ = 0;
    gfx::Shader* shader_ = nullptr;
};

} // namespace render
