#pragma once

#include "Params.h"
#include "gfx/Framebuffer.h"
#include "gfx/GpuTimer.h"
#include "gfx/Mesh.h"
#include "render/DebugGridRenderer.h"
#include "render/PostProcess.h"
#include "render/RenderContext.h"
#include "render/ShorelineRenderer.h"
#include "render/SkyRenderer.h"
#include "render/WaterRenderer.h"

namespace gfx {
class ShaderLibrary;
}

namespace render {

struct RenderStats {
    float sceneGpuMs = 0.0f; // smoothed GPU time of the HDR scene pass
    float postGpuMs = 0.0f;  // smoothed GPU time of bloom + tone mapping
    int drawCalls = 0;
};

// Runs the frame's passes (§8 of the plan) into an RGBA16F scene FBO, then post-processes to the
// default framebuffer. ImGui is drawn afterwards by the App.
class Renderer {
public:
    bool init(gfx::ShaderLibrary& shaders, const Params& params);
    void render(const RenderContext& ctx);
    const RenderStats& stats() const { return stats_; }

private:
    gfx::Framebuffer hdr_;
    gfx::FullscreenTriangle fullscreen_;
    SkyRenderer sky_;
    ShorelineRenderer shore_;
    WaterRenderer water_;
    DebugGridRenderer grid_;
    PostProcess post_;
    gfx::GpuTimer sceneTimer_;
    gfx::GpuTimer postTimer_;
    RenderStats stats_;
};

} // namespace render
