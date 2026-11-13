#include "gfx/Mesh.h"

#include "gfx/GLCheck.h"

namespace gfx {

Mesh::~Mesh() { destroy(); }

void Mesh::create(GLenum primitive, const void* vertices, size_t vertexBytes, GLsizei stride,
                  std::initializer_list<VertexAttrib> attribs, const uint32_t* indices, size_t indexCount) {
    destroy();
    primitive_ = primitive;

    glGenVertexArrays(1, &vao_);
    glBindVertexArray(vao_);

    glGenBuffers(1, &vbo_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    GL_CHECK(glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertexBytes), vertices, GL_STATIC_DRAW));

    for (const VertexAttrib& a : attribs) {
        glEnableVertexAttribArray(a.index);
        GL_CHECK(glVertexAttribPointer(a.index, a.components, a.type, a.normalized, stride,
                                       reinterpret_cast<const void*>(a.offset)));
    }

    if (indices && indexCount > 0) {
        glGenBuffers(1, &ebo_);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_);
        GL_CHECK(glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(indexCount * sizeof(uint32_t)),
                              indices, GL_STATIC_DRAW));
        count_ = static_cast<GLsizei>(indexCount);
    } else {
        count_ = static_cast<GLsizei>(vertexBytes / static_cast<size_t>(stride));
    }

    glBindVertexArray(0);
}

void Mesh::draw() const {
    if (!vao_) return;
    glBindVertexArray(vao_);
    if (ebo_) {
        GL_CHECK(glDrawElements(primitive_, count_, GL_UNSIGNED_INT, nullptr));
    } else {
        GL_CHECK(glDrawArrays(primitive_, 0, count_));
    }
    glBindVertexArray(0);
}

void Mesh::setInstanceAttribs(GLuint buffer, GLsizei stride, std::initializer_list<VertexAttrib> attribs) {
    if (!vao_) return;
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    for (const VertexAttrib& a : attribs) {
        glEnableVertexAttribArray(a.index);
        GL_CHECK(glVertexAttribPointer(a.index, a.components, a.type, a.normalized, stride,
                                       reinterpret_cast<const void*>(a.offset)));
        glVertexAttribDivisor(a.index, 1);
    }
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void Mesh::drawInstanced(GLsizei instances) const {
    if (!vao_ || instances <= 0) return;
    glBindVertexArray(vao_);
    if (ebo_) {
        GL_CHECK(glDrawElementsInstanced(primitive_, count_, GL_UNSIGNED_INT, nullptr, instances));
    } else {
        GL_CHECK(glDrawArraysInstanced(primitive_, 0, count_, instances));
    }
    glBindVertexArray(0);
}

void Mesh::drawInstancedRange(GLsizei first, GLsizei count, GLsizei instances) const {
    if (!vao_ || !ebo_ || instances <= 0 || count <= 0) return;
    glBindVertexArray(vao_);
    const auto offset = static_cast<uintptr_t>(first) * sizeof(uint32_t);
    GL_CHECK(glDrawElementsInstanced(primitive_, count, GL_UNSIGNED_INT, reinterpret_cast<const void*>(offset),
                                     instances));
    glBindVertexArray(0);
}

void Mesh::destroy() {
    if (ebo_) glDeleteBuffers(1, &ebo_);
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
    vao_ = vbo_ = ebo_ = 0;
    count_ = 0;
}

FullscreenTriangle::~FullscreenTriangle() {
    if (vao_) glDeleteVertexArrays(1, &vao_);
}

void FullscreenTriangle::draw() {
    if (!vao_) glGenVertexArrays(1, &vao_);
    glBindVertexArray(vao_);
    GL_CHECK(glDrawArrays(GL_TRIANGLES, 0, 3));
    glBindVertexArray(0);
}

} // namespace gfx
