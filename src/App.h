#pragma once

#include "Params.h"
#include "gfx/Camera.h"
#include "render/Renderer.h"
#include "sim/FlowField.h"
#include "sim/LanternSim.h"
#include "sim/WaveModel.h"
#include "ui/DebugUI.h"

#include <memory>
#include <string>

struct GLFWwindow;

namespace gfx {
class ShaderLibrary;
}

enum class StartCamera { Orbit, Reference, High };

struct AppOptions {
    int windowWidth = 1280;
    int windowHeight = 720;
    std::string screenshotPath; // non-empty: render `frames` frames, save the last one, exit
    int frames = 60;
    StartCamera camera = StartCamera::Orbit;
    bool hideUi = false;
    int lanternCount = 0; // > 0 overrides Params::Lanterns::count
    int lanternSeed = 0;  // > 0 overrides Params::Lanterns::seed
    bool waveCheck = false; // screenshot mode: run the CPU-vs-GPU wave check on the last frame
    bool flowCheck = false; // screenshot mode: run the CPU-vs-GPU flow check on the last frame
    bool flowArrows = false; // start with the flow arrows shown
    bool trails = false;     // start with the lantern trails shown
};

class App {
public:
    static constexpr double kFixedDt = 1.0 / 120.0;
    static constexpr int kMaxSubsteps = 8;

    explicit App(AppOptions options);
    ~App();
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    // Returns the process exit code.
    int run();

private:
    // Screenshot-mode report on stdout. Returns a non-zero exit code if a requested check failed.
    int printSummary(double perfStart, int frame, int fbW, int fbH);
    bool init();
    void shutdown();
    void applyReferenceCamera();
    void applyOrbitCamera();
    void applyHighCamera();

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
    DebugUI ui_;
    FrameStats stats_;

    GLFWwindow* window_ = nullptr;
    bool imguiReady_ = false;
    std::unique_ptr<gfx::ShaderLibrary> shaders_;
    std::unique_ptr<render::Renderer> renderer_;
    std::string shaderStatus_;

    double accumulator_ = 0.0;
    bool showUi_ = true;
    bool vsyncApplied_ = true;
    bool screenshotRequested_ = false;

    bool dragging_ = false;
    double lastCursorX_ = 0.0, lastCursorY_ = 0.0;
    float pendingScroll_ = 0.0f;

    double smoothedFrameDt_ = 0.0;
};
