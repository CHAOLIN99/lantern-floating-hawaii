#pragma once

#include "Params.h"
#include "gfx/Framebuffer.h"
#include "gfx/GpuTimer.h"
#include "gfx/Mesh.h"
#include "render/DebugGridRenderer.h"
#include "render/DebugLines.h"
#include "render/FlowDebug.h"
#include "render/LanternRenderer.h"
#include "render/LanternTrails.h"
#include "render/PostProcess.h"
#include "render/RenderContext.h"
#include "render/ShorelineRenderer.h"
#include "render/SkyRenderer.h"
#include "render/WaterRenderer.h"
#include "render/WaveCheck.h"

namespace gfx {
class ShaderLibrary;
}

namespace render {

struct RenderStats {
    float sceneGpuMs = 0.0f; // smoothed GPU time of the HDR scene pass
    float postGpuMs = 0.0f;  // smoothed GPU time of bloom + tone mapping
    int drawCalls = 0;
    int waterVertices = 0;
    int waterTriangles = 0;
    int lanternInstances = 0; // lanterns drawn this frame
    int flowArrows = 0;       // flow debug arrows drawn this frame
};

// Runs the frame's passes (§8 of the plan) into an RGBA16F scene FBO, then post-processes to the
// default framebuffer. ImGui is drawn afterwards by the App.
class Renderer {
public:
    bool init(gfx::ShaderLibrary& shaders, const Params& params);
    void render(const RenderContext& ctx);
    const RenderStats& stats() const { return stats_; }

    // The wave check runs during the next rendered frame (it needs that frame's water depth).
    void requestWaveCheck() { waveCheck_.request(); }
    void clearWaveCheck() { waveCheck_.clear(); }
    const WaveCheckResult& waveCheckResult() const { return waveCheck_.result(); }
    void requestFlowCheck() { flowDebug_.requestCheck(); }
    const FlowCheckResult& flowCheckResult() const { return flowDebug_.checkResult(); }

private:
    gfx::Framebuffer hdr_;
    gfx::FullscreenTriangle fullscreen_;
    SkyRenderer sky_;
    ShorelineRenderer shore_;
    WaterRenderer water_;
    LanternRenderer lanterns_;
    DebugGridRenderer grid_;
    DebugLines lines_;
    WaveCheck waveCheck_;
    FlowDebug flowDebug_;
    LanternTrails trails_;
    PostProcess post_;
    gfx::GpuTimer sceneTimer_;
    gfx::GpuTimer postTimer_;
    RenderStats stats_;
};

} // namespace render
