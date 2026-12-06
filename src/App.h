#pragma once

#include "DemoDirector.h"
#include "Params.h"
#include "fx/FireEmitter.h"
#include "fx/LodManager.h"
#include "fx/ParticleSystem.h"
#include "fx/SmokeEmitter.h"
#include "gfx/Camera.h"
#include "render/Renderer.h"
#include "sim/FlowField.h"
#include "sim/LanternSim.h"
#include "sim/RippleSim.h"
#include "sim/WaveModel.h"
#include "ui/DebugUI.h"

#include <memory>
#include <string>
#include <vector>

struct GLFWwindow;
class UiTest;

namespace gfx {
class ShaderLibrary;
}

enum class StartCamera { Orbit, Reference, High, Lantern };

struct AppOptions {
    int windowWidth = 1280;
    int windowHeight = 720;
    std::string screenshotPath; // non-empty: render `frames` frames, save the last one, exit
    std::string demoPath;       // non-empty: record the scripted demo MP4 via ffmpeg, then exit
    // Non-empty: during screenshot/series capture, also save PNGs at --series-times (sim seconds).
    // Names: <prefix>_t0.png, <prefix>_t01.png, … for 0, 0.1, …
    std::string seriesPrefix;
    std::vector<float> seriesTimes; // empty → default 0, 0.1, 0.2, 0.5 when seriesPrefix is set
    int frames = 60;
    StartCamera camera = StartCamera::Orbit;
    bool hideUi = false;
    int lanternCount = 0; // > 0 overrides Params::Lanterns::count
    int lanternSeed = 0;  // > 0 overrides Params::Lanterns::seed
    bool waveCheck = false; // screenshot mode: run the CPU-vs-GPU wave check on the last frame
    bool flowCheck = false; // screenshot mode: run the CPU-vs-GPU flow check on the last frame
    bool flowArrows = false; // start with the flow arrows shown
    bool trails = false;     // start with the lantern trails shown
    bool noFire = false;     // start with the fire particles off
    bool noSmoke = false;    // start with the smoke wisps off
    bool noReflection = false; // start with the planar reflection off
    bool noRipples = false;    // start with the ripple field off
    bool rippleCheck = false;  // screenshot mode: force a field re-center and check for seams
    bool autoSplat = false;    // screenshot mode: drop a mouse-sized splat ahead of the camera once
    int lightCount = -1;       // >= 0 overrides Params::Lights::count
    bool uiTest = false;       // click through every panel control in a hidden window, then exit
    // Web build only: CSS selector of the element whose size the canvas follows (empty: fixed
    // --window size).
    std::string canvasContainer;
};

// Particle-count statistics over the timed frames of a --screenshot run.
struct ParticleRunStats {
    int frames = 0;
    int minAlive = 0, maxAlive = 0;
    double sumAlive = 0.0;
    double sumFireStepMs = 0.0; // per frame: all fire steps of the frame
    double sumPrepareMs = 0.0;
    float maxReachSide = 0.0f, maxReachTop = 0.0f;
    float flickerMin = 2.0f, flickerMax = 0.0f;

    void add(int alive, double fireMs, double smokeMs, double prepareMs, const fx::FireStats& fire,
             const fx::SmokeStats& smoke, float fMin, float fMax);

    double sumSmokeStepMs = 0.0;
    int minSmoke = 0, maxSmoke = 0;
    double sumSmoke = 0.0;
};

class App {
public:
    static constexpr double kFixedDt = 1.0 / 120.0;
    static constexpr int kMaxSubsteps = 8;

    explicit App(AppOptions options);
    ~App();
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    // Returns the process exit code. In the browser it hands the loop to requestAnimationFrame and
    // does not return.
    int run();

private:
    // State of the main loop that run() sets up and each frame() advances.
    struct RunLoop {
        bool demo = false;
        bool screenshot = false;
        bool series = false;
        bool capture = false;
        bool timedCapture = false; // screenshot or series: stop after options_.frames
        double captureDt = 0.0;    // fixed frame time while capturing
        double last = 0.0;         // glfwGetTime() at the previous frame
        double perfStart = 0.0;    // start of the timed frames
        int frame = 0;
        bool demoStarted = false;
        std::vector<float> seriesTimes;
        size_t seriesNext = 0;
        int exitCode = 0;
    };

    // One iteration of the main loop. Returns false once the loop should stop.
    bool frame();

    // Screenshot-mode report on stdout. Returns a non-zero exit code if a requested check failed.
    int printSummary(double perfStart, int frame, int fbW, int fbH);
    bool init();
    void shutdown();
    void applyReferenceCamera();
    void applyOrbitCamera();
    void applyHighCamera();
    void applyFollowCamera();
    void updateFollowCamera();

    void processInput(float realDt);
    void updateWaves();
    void advanceSimulation(double frameDt);
    void stepSimulation(double dt);
    void render();
    void drawUi();
    void handleUiActions(const UiActions& actions);
    void updateFrameStats(double realDt);

    static void onKey(GLFWwindow* window, int key, int scancode, int action, int mods);
    static void onScroll(GLFWwindow* window, double dx, double dy);
    static void onWindowRefresh(GLFWwindow* window);

    AppOptions options_;
    Params params_;
    gfx::Camera camera_;
    sim::WaveModel waves_;
    sim::FlowField flow_;
    sim::LanternSim lanterns_;
    std::unique_ptr<sim::RippleSim> ripples_; // GL objects: reset in shutdown() before the context
    fx::ParticleSystem particles_;
    fx::LodManager lod_;
    fx::FireEmitter fire_;
    fx::SmokeEmitter smoke_;
    DebugUI ui_;
    FrameStats stats_;
    ParticleRunStats particleRun_;
    sim::RippleShiftCheck rippleCheck_;

    // Follow-lantern camera: the orbit target tracks lantern `followIndex_` while its seed matches.
    bool following_ = false;
    int followIndex_ = -1;
    uint32_t followSeed_ = 0;

    GLFWwindow* window_ = nullptr;
    bool imguiReady_ = false;
    std::unique_ptr<gfx::ShaderLibrary> shaders_;
    std::unique_ptr<render::Renderer> renderer_;
    std::string shaderStatus_;
    std::unique_ptr<UiTest> uiTest_; // --ui-test only

    double accumulator_ = 0.0;
    bool showUi_ = true;     // toolbar and panel; --no-ui hides both, the demo script drives it
    bool panelOpen_ = false; // full settings panel (toolbar Settings button, F1)
    bool vsyncApplied_ = true;
    bool screenshotRequested_ = false;
    bool autoSplatDone_ = false;
    bool leftWasDown_ = false;

    bool dragging_ = false;
    double lastCursorX_ = 0.0, lastCursorY_ = 0.0;
    float pendingScroll_ = 0.0f;

    double smoothedFrameDt_ = 0.0;
    RunLoop loop_;

    void queueMouseSplat(float cursorX, float cursorY);
    void queueAutoSplat();

    DemoDirector demo_;
    std::vector<unsigned char> demoRgb_;
    std::vector<glm::vec2> demoSplats_;
};
