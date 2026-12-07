#pragma once

#include "Params.h"

#include <array>
#include <string>

namespace gfx {
class Camera;
}
namespace sim {
class FlowField;
class WaveModel;
struct LanternStats;
struct RippleStats;
struct RippleShiftCheck;
} // namespace sim
namespace fx {
struct FireStats;
struct LodStats;
struct SmokeStats;
}
namespace render {
struct FlowCheckResult;
struct LightStats;
struct WaveCheckResult;
} // namespace render

struct FrameStats {
    static constexpr int kHistory = 120;

    float fps = 0.0f;
    float frameMs = 0.0f;
    float simMs = 0.0f;      // CPU time spent in fixed steps this frame
    int substeps = 0;        // fixed steps taken this frame
    double simTime = 0.0;    // seconds of simulated time
    long long totalSteps = 0;
    float reflectionGpuMs = 0.0f; // smoothed GPU time of the planar reflection pass
    int reflectionW = 0, reflectionH = 0;
    float sceneGpuMs = 0.0f; // smoothed GPU time of the HDR scene pass
    float postGpuMs = 0.0f;  // smoothed GPU time of bloom + tone mapping
    float rippleGpuMs = 0.0f; // smoothed GPU time of the ripple passes
    int drawCalls = 0;
    int waterVertices = 0;
    int waterTriangles = 0;
    int lanternInstances = 0;
    int flowArrows = 0;
    float fireMs = 0.0f;           // CPU time of this frame's fire steps
    float smokeMs = 0.0f;          // CPU time of this frame's smoke steps
    int particlesAlive = 0;
    int particleCapacity = 0;
    int fireInstances = 0;
    int smokeInstances = 0;
    int farGlowInstances = 0;
    int lodNear = 0, lodMid = 0, lodFar = 0;
    float particlePrepareMs = 0.0f; // CPU time to build and upload the sprites
    int framebufferW = 0, framebufferH = 0; // canvas / default FB pixels
    int sceneW = 0, sceneH = 0;             // HDR scene size (may be capped on web)
    int windowW = 0, windowH = 0;
    std::array<float, kHistory> frameMsHistory{};
    int historyOffset = 0;

    void push(float ms) {
        frameMsHistory[static_cast<size_t>(historyOffset)] = ms;
        historyOffset = (historyOffset + 1) % kHistory;
    }
};

// Requests from the UI that the App carries out after drawing.
struct UiActions {
    bool togglePanel = false;
    bool reloadShaders = false;
    bool referenceCamera = false;
    bool resetOrbitCamera = false;
    bool highCamera = false;
    bool followLantern = false;
    bool toggleCameraMode = false;
    bool saveScreenshot = false;
    bool runWaveCheck = false;
    bool clearWaveCheck = false;
    bool runFlowCheck = false;
    bool runRippleCheck = false;
    bool respawnLanterns = false;
};

// Read-only state the panel displays.
struct UiInputs {
    const FrameStats& stats;
    const gfx::Camera& camera;
    const sim::WaveModel& waves;
    const sim::FlowField& flow;
    const sim::LanternStats& lanterns;
    const fx::FireStats& fire;
    const fx::SmokeStats& smoke;
    const fx::LodStats& lod;
    const sim::RippleStats& ripples;
    const sim::RippleShiftCheck& rippleCheck;
    const render::WaveCheckResult& waveCheck;
    const render::FlowCheckResult& flowCheck;
    const render::LightStats& lights;
    unsigned reflectionTexture; // GL texture name of the planar reflection (0: none)
    unsigned rippleTexture;     // GL texture name of the ripple field preview (0: none)
    const std::string& shaderStatus;
};

class DebugUI {
public:
    // Installs the panel font and theme; call once after ImGui::CreateContext().
    // framebufferScale is framebuffer pixels per window point (2 on Retina).
    static void setupStyle(float framebufferScale);
    // Thin bar along the top of the window: opens the panel, switches the camera, pauses, captures,
    // and turns the debug views on and off in one click. Shown while the panel is closed.
    void drawToolbar(Params& params, const FrameStats& stats, const std::string& shaderStatus, bool panelOpen,
                     UiActions& actions);
    // The full settings panel, placed below the toolbar when drawToolbar ran this frame.
    void draw(Params& params, const UiInputs& in, UiActions& actions);
    // Keeps the toolbar and a newly placed panel below the top `points` of the window, which a web
    // page may cover with its own header (platform::uiTopInset()). 0 on desktop.
    void setTopInset(float points) { topInset_ = points; }

private:
    float toolbarBottom_ = 0.0f; // screen y of the toolbar's lower edge; 0 while it is not drawn
    float topInset_ = 0.0f;
};
