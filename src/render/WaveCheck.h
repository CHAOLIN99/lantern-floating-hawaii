#pragma once

#include "gfx/Framebuffer.h"
#include "render/RenderContext.h"

#include <glad/gl.h>
#include <glm/glm.hpp>

#include <vector>

namespace gfx {
class FullscreenTriangle;
class Shader;
class ShaderLibrary;
} // namespace gfx

namespace render {

class DebugLines;
class WaterRenderer;

struct WaveCheckResult {
    static constexpr float kTolerance = 0.01f; // m (§11 M2)

    bool valid = false;
    float time = 0.0f;          // sim time of the check
    int points = 0;             // points sampled with WaveModel::sample
    float maxGpuError = 0.0f;   // max |CPU height - GLSL height| at the same points, m
    int meshPoints = 0;         // points covered by the rendered water mesh
    float maxMeshError = 0.0f;  // max |marker height - rendered mesh height| at the marker's XZ, m
    float meanMeshError = 0.0f;
    float maxResidual = 0.0f;   // largest horizontal miss left by the 3-step rest-position search, m

    bool passed() const {
        return valid && meshPoints == points && maxGpuError < kTolerance && maxMeshError < kTolerance;
    }
};

// M2 debug check. Samples random on-screen water points with the CPU WaveModel and compares them
// (a) with the GLSL wave functions evaluated on the GPU at the same points, and (b) with the
// rendered water mesh: for each point the grid is drawn through water.vert into one pixel whose
// center is exactly the point's XZ (top-down orthographic), so the rasterizer returns the mesh
// height there with no occlusion or pixel-footprint error. Draws a marker at every point.
class WaveCheck {
public:
    static constexpr int kPoints = 100;

    WaveCheck() = default;
    ~WaveCheck();
    WaveCheck(const WaveCheck&) = delete;
    WaveCheck& operator=(const WaveCheck&) = delete;

    bool init(gfx::ShaderLibrary& shaders);
    void request() { pending_ = true; }
    bool pending() const { return pending_; }
    void clear();

    // Runs a requested check (after the water pass of this frame). Changes the framebuffer
    // binding and viewport; `scene` is bound again on return.
    void run(const RenderContext& ctx, const WaterRenderer& water, const gfx::Framebuffer& scene,
             gfx::FullscreenTriangle& fullscreen);
    // Adds a marker for every point at its current CPU-sampled height (green: within tolerance,
    // red: outside, yellow: not measured).
    void addMarkers(const RenderContext& ctx, DebugLines& lines) const;

    const WaveCheckResult& result() const { return result_; }

private:
    void pickPoints(const RenderContext& ctx);
    void measureMesh(const RenderContext& ctx, const WaterRenderer& water, const std::vector<glm::vec3>& markers);
    float measureGpu(gfx::FullscreenTriangle& fullscreen, const std::vector<glm::vec3>& markers);

    bool pending_ = false;
    unsigned runs_ = 0;
    std::vector<glm::vec2> points_;
    std::vector<float> pointError_; // per point: mesh error in m, or < 0 if not measured
    WaveCheckResult result_;

    gfx::Framebuffer target_; // kPoints x 1 RGBA32F, one texel per point
    GLuint pointTex_ = 0;     // kPoints x 1 RG32F query positions
    gfx::Shader* gpuShader_ = nullptr;
    gfx::Shader* surfaceShader_ = nullptr;
};

} // namespace render
