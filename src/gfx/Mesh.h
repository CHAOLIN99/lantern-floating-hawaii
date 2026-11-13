#pragma once

#include <glad/gl.h>

#include <cstddef>
#include <cstdint>
#include <initializer_list>

namespace gfx {

struct VertexAttrib {
    GLuint index;
    GLint components;
    GLenum type;
    GLboolean normalized;
    size_t offset;
};

// A VAO with one interleaved vertex buffer and an optional 32-bit index buffer.
class Mesh {
public:
    Mesh() = default;
    ~Mesh();
    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;

    void create(GLenum primitive, const void* vertices, size_t vertexBytes, GLsizei stride,
                std::initializer_list<VertexAttrib> attribs, const uint32_t* indices = nullptr,
                size_t indexCount = 0);
    void draw() const;
    // Adds per-instance attributes (divisor 1) sourced from `buffer`, which the caller owns and fills.
    void setInstanceAttribs(GLuint buffer, GLsizei stride, std::initializer_list<VertexAttrib> attribs);
    void drawInstanced(GLsizei instances) const;
    // Indexed meshes only: draws `count` indices starting at index `first`.
    void drawInstancedRange(GLsizei first, GLsizei count, GLsizei instances) const;
    GLsizei count() const { return count_; }
    void destroy();

    GLuint vao() const { return vao_; }

private:
    GLuint vao_ = 0;
    GLuint vbo_ = 0;
    GLuint ebo_ = 0;
    GLenum primitive_ = GL_TRIANGLES;
    GLsizei count_ = 0;
};

// Draws one triangle covering the viewport; the vertex shader builds positions from gl_VertexID.
class FullscreenTriangle {
public:
    FullscreenTriangle() = default;
    ~FullscreenTriangle();
    FullscreenTriangle(const FullscreenTriangle&) = delete;
    FullscreenTriangle& operator=(const FullscreenTriangle&) = delete;

    void draw();

private:
    GLuint vao_ = 0; // core profile needs a bound VAO even without attributes
};

} // namespace gfx
