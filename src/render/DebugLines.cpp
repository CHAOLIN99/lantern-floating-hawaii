#include "render/DebugLines.h"

#include "gfx/GLCheck.h"
#include "gfx/Shader.h"

#include <cstddef>

namespace render {

DebugLines::~DebugLines() {
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
}

bool DebugLines::init(gfx::ShaderLibrary& shaders) {
    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<const void*>(offsetof(Vertex, pos)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<const void*>(offsetof(Vertex, color)));
    glBindVertexArray(0);

    shader_ = &shaders.create("debug_lines.vert", "debug_lines.frag");
    return shader_->valid();
}

void DebugLines::add(const glm::vec3& a, const glm::vec3& b, const glm::vec3& color) {
    verts_.push_back({a, color});
    verts_.push_back({b, color});
}

int DebugLines::draw(const RenderContext& ctx, float fadeDistance) {
    if (verts_.empty() || !shader_->valid()) return 0;

    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    const GLsizeiptr bytes = static_cast<GLsizeiptr>(verts_.size() * sizeof(Vertex));
    glBufferData(GL_ARRAY_BUFFER, bytes, nullptr, GL_STREAM_DRAW); // orphan the previous frame's data
    GL_CHECK(glBufferSubData(GL_ARRAY_BUFFER, 0, bytes, verts_.data()));
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    shader_->use();
    shader_->set("uViewProj", ctx.viewProj);
    shader_->set("uCameraPos", ctx.cameraPos);
    shader_->set("uFadeDistance", fadeDistance);
    glBindVertexArray(vao_);
    GL_CHECK(glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(verts_.size())));
    glBindVertexArray(0);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    return 1;
}

} // namespace render
