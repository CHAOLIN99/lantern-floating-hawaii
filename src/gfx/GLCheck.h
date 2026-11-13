#pragma once

#include <glad/gl.h>

namespace gfx {

// Reports every pending glGetError() with the call site. Returns true if no error was pending.
bool checkGLError(const char* expr, const char* file, int line);

} // namespace gfx

#ifndef NDEBUG
#define GL_CHECK(call)                                    \
    do {                                                  \
        call;                                             \
        ::gfx::checkGLError(#call, __FILE__, __LINE__);   \
    } while (0)
#else
#define GL_CHECK(call) call
#endif
