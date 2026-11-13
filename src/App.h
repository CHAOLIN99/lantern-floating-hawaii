#pragma once

#include "Params.h"
#include "gfx/Camera.h"
#include "ui/DebugUI.h"

#include <memory>
#include <string>

struct GLFWwindow;

namespace gfx {
class Mesh;
class Shader;
class ShaderLibrary;
} // namespace gfx

struct AppOptions {
    int windowWidth = 1280;
    int windowHeight = 720;
    std::string screenshotPath; // non-empty: render `frames` frames, save the last one, exit
    int frames = 60;
    bool referenceCamera = false;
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
    bool init();
    void shutdown();
    void buildGrid();
    void applyReferenceCamera();
    void applyOrbitCamera();

    void processInput(float realDt);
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
    DebugUI ui_;
    FrameStats stats_;

    GLFWwindow* window_ = nullptr;
    bool imguiReady_ = false;
    std::unique_ptr<gfx::ShaderLibrary> shaders_;
    gfx::Shader* gridShader_ = nullptr;
    std::unique_ptr<gfx::Mesh> gridMesh_;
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
