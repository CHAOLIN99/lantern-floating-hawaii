#include "gfx/GLCheck.h"

#include <cstdio>

namespace gfx {

namespace {

const char* glErrorName(GLenum err) {
    switch (err) {
    case GL_INVALID_ENUM: return "GL_INVALID_ENUM";
    case GL_INVALID_VALUE: return "GL_INVALID_VALUE";
    case GL_INVALID_OPERATION: return "GL_INVALID_OPERATION";
    case GL_INVALID_FRAMEBUFFER_OPERATION: return "GL_INVALID_FRAMEBUFFER_OPERATION";
    case GL_OUT_OF_MEMORY: return "GL_OUT_OF_MEMORY";
    default: return "unknown GL error";
    }
}

} // namespace

bool checkGLError(const char* expr, const char* file, int line) {
    bool ok = true;
    for (GLenum err = glGetError(); err != GL_NO_ERROR; err = glGetError()) {
        std::fprintf(stderr, "[GL] %s (0x%04X) after %s at %s:%d\n", glErrorName(err), err, expr, file, line);
        ok = false;
    }
    return ok;
}

} // namespace gfx
