#pragma once

#include <glad/gl.h>

namespace gfx {

// An FBO with one color texture and an optional depth texture (both sampleable, linear/clamped color).
// With colorFormat GL_NONE it is depth-only (e.g. a copy of another FBO's depth).
class Framebuffer {
public:
    Framebuffer() = default;
    ~Framebuffer();
    Framebuffer(const Framebuffer&) = delete;
    Framebuffer& operator=(const Framebuffer&) = delete;

    // (Re)creates the attachments. `colorFormat` is a sized internal format such as GL_RGBA16F.
    bool create(int width, int height, GLenum colorFormat, bool withDepth);
    void destroy();

    // Binds the FBO as the draw target and sets the viewport to its size.
    void bind() const;

    bool matches(int width, int height) const { return fbo_ != 0 && width == width_ && height == height_; }
    GLuint id() const { return fbo_; }
    GLuint colorTexture() const { return color_; }
    GLuint depthTexture() const { return depth_; }
    int width() const { return width_; }
    int height() const { return height_; }

private:
    GLuint fbo_ = 0;
    GLuint color_ = 0;
    GLuint depth_ = 0;
    int width_ = 0;
    int height_ = 0;
};

} // namespace gfx
