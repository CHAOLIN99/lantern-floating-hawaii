#pragma once

// GL calls that differ between desktop OpenGL 4.1 core and the WebGL 2 build (Emscripten). The rest
// of the renderer is the same code on both; the remaining platform branches test
// `kWebGL` or `__EMSCRIPTEN__` directly, mostly in App.cpp (main loop, window hints, swap) and
// platform/PageHooks.cpp.

#include <glad/gl.h>

#include <string>

namespace gfx {

#ifdef __EMSCRIPTEN__
inline constexpr bool kWebGL = true;
#else
inline constexpr bool kWebGL = false;
#endif

// GLSL version directive for Dear ImGui's OpenGL backend.
const char* imguiGlslVersion();

// WebGL 2: enables the one extension the renderer cannot run without, EXT_color_buffer_float (float
// render targets). Returns false and names it in `missing` when the browser lacks it. Core on
// desktop: always true.
bool checkWebGlExtensions(std::string& missing);

// gl_ClipDistance (WEBGL_clip_cull_distance) and GL_DEPTH_CLAMP (EXT_depth_clamp): core on desktop,
// optional on the web, where Firefox, Safari and some GPUs lack them. Without them
// adaptShaderSource rewrites the shaders that need them (see there), and the GL enables are skipped.
bool clipDistanceAvailable();
bool depthClampAvailable();

// GL_TIME_ELAPSED queries: core on desktop; EXT_disjoint_timer_query_webgl2 on the web, which some
// browsers do not expose.
bool gpuTimersAvailable();

// True if the GPU reported a disjoint event (for example a clock change) since the last call, which
// invalidates timer results still in flight. Never on desktop.
bool gpuTimerDisjoint();

// EXT_texture_filter_anisotropic (optional on both: without it the detail normals filter less sharply
// at grazing angles).
bool anisotropicFilteringAvailable();

// glPolygonMode for the wireframe debug view: core on desktop; WEBGL_polygon_mode on the web.
// Returns false (and changes nothing) when the browser lacks it.
bool setPolygonMode(GLenum mode);

// GL_PROGRAM_POINT_SIZE: state on desktop; WebGL 2 always takes the size from gl_PointSize.
void setProgramPointSize(bool on);

// Copies `bytes` from the bound GL_PIXEL_PACK_BUFFER into `dst` (the caller has waited on its fence).
// Desktop maps the buffer; WebGL 2 cannot map for reading and uses getBufferSubData. Returns false
// if the GL reported an error.
bool readPackBuffer(GLsizeiptr bytes, void* dst);

// The bound GL_PIXEL_PACK_BUFFER is about to be filled again by glReadPixels. Desktop leaves it
// allocated once. WebGL re-specifies it (`bytes`, GL_STREAM_READ) first. Chrome's fenceSync keeps a
// shadow copy of every GL_STREAM_READ buffer written since the previous fence, and getBufferSubData
// does not release that shadow for this readback: the "written, then fenced, but written again"
// warning still fires when the copy runs on the signaled fence, one frame later, or before the sync
// is deleted. Re-specifying the buffer frees the shadow. The glReadPixels that follows is what
// readPackBuffer copies, on the same frame as before.
void reallocatePackBuffer(GLsizeiptr bytes);

// Turns a preprocessed shader written for `#version 410 core` into the platform's dialect. Desktop:
// unchanged. WebGL 2: GLSL ES 3.00 (see GLPlatform.cpp). Returns false with a message in `err` if
// the source does not start with the expected version directive. `clipVarying` carries the
// clip-distance fallback from a program's vertex shader (which sets it) to its fragment shader
// (which reads it): adapt the vertex shader first.
bool adaptShaderSource(std::string& source, GLenum stage, bool& clipVarying, std::string& err);

} // namespace gfx
