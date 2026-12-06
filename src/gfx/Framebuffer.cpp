#include "gfx/Framebuffer.h"

#include "gfx/GLCheck.h"

#include <cstdio>

namespace gfx {

Framebuffer::~Framebuffer() { destroy(); }

bool Framebuffer::create(int width, int height, GLenum colorFormat, bool withDepth) {
    destroy();
    if (width <= 0 || height <= 0) return false;
    width_ = width;
    height_ = height;

    if (colorFormat != GL_NONE) {
        // External format must match the component count of the sized internal format (RG32F / R16F
        // for the ripple field, RGBA16F for the scene, …).
        GLenum format = GL_RGBA;
        if (colorFormat == GL_R8 || colorFormat == GL_R16F || colorFormat == GL_R32F) {
            format = GL_RED;
        } else if (colorFormat == GL_RG8 || colorFormat == GL_RG16F || colorFormat == GL_RG32F) {
            format = GL_RG;
        }
        glGenTextures(1, &color_);
        glBindTexture(GL_TEXTURE_2D, color_);
        GL_CHECK(glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(colorFormat), width, height, 0, format, GL_FLOAT,
                              nullptr));
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }

    if (withDepth) {
        glGenTextures(1, &depth_);
        glBindTexture(GL_TEXTURE_2D, depth_);
        GL_CHECK(glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, width, height, 0, GL_DEPTH_COMPONENT,
                              GL_UNSIGNED_INT, nullptr));
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glBindTexture(GL_TEXTURE_2D, 0);

    glGenFramebuffers(1, &fbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    if (color_) {
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color_, 0);
    } else {
        const GLenum none = GL_NONE; // glDrawBuffers: GL ES 3.0 / WebGL 2 have no glDrawBuffer
        glDrawBuffers(1, &none);
        glReadBuffer(GL_NONE);
    }
    if (depth_) glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth_, 0);
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        std::fprintf(stderr, "[Framebuffer] incomplete (0x%x) at %dx%d\n", status, width, height);
        destroy();
        return false;
    }
    return true;
}

void Framebuffer::destroy() {
    if (fbo_) glDeleteFramebuffers(1, &fbo_);
    if (color_) glDeleteTextures(1, &color_);
    if (depth_) glDeleteTextures(1, &depth_);
    fbo_ = color_ = depth_ = 0;
    width_ = height_ = 0;
}

void Framebuffer::bind() const {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glViewport(0, 0, width_, height_);
}

} // namespace gfx
