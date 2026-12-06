#pragma once

// WebGL 2 build only (Emscripten). Stands in for GLAD's desktop OpenGL 4.1 loader, which is not
// built for the web: Emscripten links every GL ES 3.0 entry point statically. The desktop names
// below map onto the WebGL 2 extensions that provide the same behavior; gfx::checkWebGlExtensions()
// (src/gfx/GLPlatform.cpp) refuses to start when one of them is missing, so nothing here falls back
// silently.

#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#include <webgl/webgl2.h>
#include <webgl/webgl1_ext.h>

// Emscripten has no proc-address loader to run; the window's WebGL 2 context is already current.
template <typename ProcLoader>
inline int gladLoadGL(ProcLoader) { return 1; }

#define GL_DEPTH_CLAMP GL_DEPTH_CLAMP_EXT             // EXT_depth_clamp
#define GL_CLIP_DISTANCE0 GL_CLIP_DISTANCE0_EXT       // WEBGL_clip_cull_distance
#define GL_TIME_ELAPSED GL_TIME_ELAPSED_EXT           // EXT_disjoint_timer_query_webgl2
// Query objects are core in WebGL 2 (only the 64-bit read is an extension entry point).
inline void glGetQueryObjectiv(GLuint id, GLenum pname, GLint* value) {
    GLuint v = 0;
    glGetQueryObjectuiv(id, pname, &v);
    *value = static_cast<GLint>(v);
}
#define glGetQueryObjectui64v glGetQueryObjectui64vEXT
#define GL_LINE GL_LINE_WEBGL                         // WEBGL_polygon_mode (optional, wireframe only)
#define GL_FILL GL_FILL_WEBGL
