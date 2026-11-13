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
    void destroy();

    GLuint vao() const { return vao_; }

private:
    GLuint vao_ = 0;
    GLuint vbo_ = 0;
    GLuint ebo_ = 0;
    GLenum primitive_ = GL_TRIANGLES;
    GLsizei count_ = 0;
};

} // namespace gfx
