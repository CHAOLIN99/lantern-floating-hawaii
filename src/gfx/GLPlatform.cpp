#include "gfx/GLPlatform.h"

#include "gfx/GLCheck.h"

#include <cstring>

#ifdef __EMSCRIPTEN__
#include <emscripten/html5_webgl.h>
#endif

namespace gfx {

namespace {

constexpr const char kDesktopVersion[] = "#version 410 core\n";

#ifdef __EMSCRIPTEN__
bool enableExtension(const char* name) {
    return emscripten_webgl_enable_extension(emscripten_webgl_get_current_context(), name);
}
#endif

} // namespace

const char* imguiGlslVersion() { return kWebGL ? "#version 300 es" : "#version 410 core"; }

bool checkWebGlExtensions(std::string& missing) {
    missing.clear();
#ifdef __EMSCRIPTEN__
    // EXT_color_buffer_float: RGBA16F / R32F / RGBA32F render targets (HDR, bloom, ripples, checks).
    // The 32-bit float targets are only read with texelFetch or glReadPixels and never blended into,
    // so neither OES_texture_float_linear nor EXT_float_blend is needed. Clip distances and depth
    // clamp are optional: see clipDistanceAvailable() and depthClampAvailable().
    if (!enableExtension("EXT_color_buffer_float")) missing = "EXT_color_buffer_float";
#endif
    return missing.empty();
}

bool clipDistanceAvailable() {
#ifdef __EMSCRIPTEN__
    static const bool available = enableExtension("WEBGL_clip_cull_distance");
    return available;
#else
    return true;
#endif
}

bool depthClampAvailable() {
#ifdef __EMSCRIPTEN__
    static const bool available = enableExtension("EXT_depth_clamp");
    return available;
#else
    return true;
#endif
}

bool gpuTimersAvailable() {
#ifdef __EMSCRIPTEN__
    static const bool available = enableExtension("EXT_disjoint_timer_query_webgl2");
    return available;
#else
    return true;
#endif
}

bool gpuTimerDisjoint() {
#ifdef __EMSCRIPTEN__
    GLint disjoint = 0;
    glGetIntegerv(GL_GPU_DISJOINT_EXT, &disjoint);
    return disjoint != 0;
#else
    return false;
#endif
}

void setProgramPointSize(bool on) {
#ifndef __EMSCRIPTEN__
    if (on) {
        glEnable(GL_PROGRAM_POINT_SIZE);
    } else {
        glDisable(GL_PROGRAM_POINT_SIZE);
    }
#else
    (void)on;
#endif
}

bool readPackBuffer(GLsizeiptr bytes, void* dst) {
#ifdef __EMSCRIPTEN__
    glGetBufferSubData(GL_PIXEL_PACK_BUFFER, 0, bytes, dst);
    return checkGLError("glGetBufferSubData", __FILE__, __LINE__);
#else
    const void* src = glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, bytes, GL_MAP_READ_BIT);
    if (!src) return false;
    std::memcpy(dst, src, static_cast<size_t>(bytes));
    glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
    return true;
#endif
}

void reallocatePackBuffer(GLsizeiptr bytes) {
    // WebGL only; see GLPlatform.h for why Chrome needs a fresh STREAM_READ storage each fill.
    if (!kWebGL) return;
    GL_CHECK(glBufferData(GL_PIXEL_PACK_BUFFER, bytes, nullptr, GL_STREAM_READ));
}

bool anisotropicFilteringAvailable() {
#ifdef __EMSCRIPTEN__
    static const bool available = enableExtension("EXT_texture_filter_anisotropic");
    return available;
#else
    return GLAD_GL_EXT_texture_filter_anisotropic != 0;
#endif
}

bool setPolygonMode(GLenum mode) {
#ifdef __EMSCRIPTEN__
    static const bool available = enableExtension("WEBGL_polygon_mode");
    if (!available) return false;
    glPolygonModeWEBGL(GL_FRONT_AND_BACK, mode);
#else
    glPolygonMode(GL_FRONT_AND_BACK, mode);
#endif
    return true;
}

bool adaptShaderSource(std::string& source, GLenum stage, bool& clipVarying, std::string& err) {
    if (source.compare(0, sizeof(kDesktopVersion) - 1, kDesktopVersion) != 0) {
        err = "expected the source to start with \"#version 410 core\"";
        return false;
    }
    if (!kWebGL) return true;
    // GLSL ES 3.00 differs from 4.10 core in the version line, has no default float precision in
    // fragment shaders and no default sampler precision, and needs the ANGLE extension for
    // gl_ClipDistance. highp matches desktop's 32-bit floats. `#line 2 0` keeps compiler messages on
    // the original line numbers. Any other difference is a compile error to fix in the shader
    // itself, not here.
    std::string header = "#version 300 es\n";
    std::string declarations;
    if (stage == GL_VERTEX_SHADER) {
        clipVarying = false;
        if (source.find("gl_ClipDistance") != std::string::npos) {
            if (clipDistanceAvailable()) {
                header += "#extension GL_ANGLE_clip_cull_distance : require\n";
            } else {
                // Without the extension the distance goes to the fragment shader, which discards
                // the pixels the clip plane would have removed. Outside the reflection pass the
                // plane is (0, 0, 0, 1): the distance is 1 everywhere and nothing is discarded.
                clipVarying = true;
                declarations = "out float vClipDistance0_;\n";
                for (size_t at; (at = source.find("gl_ClipDistance[0]")) != std::string::npos;)
                    source.replace(at, sizeof("gl_ClipDistance[0]") - 1, "vClipDistance0_");
            }
        }
    } else if (clipVarying) {
        declarations = "in float vClipDistance0_;\n";
        const std::string mainStart = "void main() {";
        const size_t at = source.find(mainStart);
        if (at == std::string::npos) {
            err = "expected \"void main() {\" for the clip-distance fallback";
            return false;
        }
        source.insert(at + mainStart.size(), " if (vClipDistance0_ < 0.0) discard;");
    }
    // Without depth clamp, far_water.vert keeps its vertices at infinity on the far plane itself.
    if (stage == GL_VERTEX_SHADER && !depthClampAvailable()) header += "#define NO_DEPTH_CLAMP 1\n";
    header += "precision highp float;\n"
              "precision highp int;\n"
              "precision highp sampler2D;\n"
              "precision highp sampler2DArray;\n" +
              declarations + "#line 2 0\n";
    source.replace(0, sizeof(kDesktopVersion) - 1, header);
    return true;
}

} // namespace gfx
