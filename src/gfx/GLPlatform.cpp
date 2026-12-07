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
    // EXT_float_blend: additive blending into the R32F ripple field. OES_texture_float_linear: those
    // float targets are sampled with GL_LINEAR. WEBGL_clip_cull_distance: gl_ClipDistance in the
    // mirrored reflection pass. EXT_depth_clamp: the far-water ring reaches the horizon.
    for (const char* name : {"EXT_color_buffer_float", "EXT_float_blend", "OES_texture_float_linear",
                             "WEBGL_clip_cull_distance", "EXT_depth_clamp"}) {
        if (!enableExtension(name)) missing += (missing.empty() ? "" : ", ") + std::string(name);
    }
#endif
    return missing.empty();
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
    // See GLPlatform.h. No desktop call: reallocating here would be a different buffer each fill.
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

bool adaptShaderSource(std::string& source, GLenum stage, std::string& err) {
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
    if (stage == GL_VERTEX_SHADER && source.find("gl_ClipDistance") != std::string::npos)
        header += "#extension GL_ANGLE_clip_cull_distance : require\n";
    header += "precision highp float;\n"
              "precision highp int;\n"
              "precision highp sampler2D;\n"
              "precision highp sampler2DArray;\n"
              "#line 2 0\n";
    source.replace(0, sizeof(kDesktopVersion) - 1, header);
    return true;
}

} // namespace gfx
