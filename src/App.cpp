#include "App.h"

#include "gfx/GLCheck.h"
#include "gfx/Mesh.h"
#include "gfx/Screenshot.h"
#include "gfx/Shader.h"

#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <utility>
#include <vector>

namespace {

constexpr double kMaxFrameDt = 0.25;           // clamp long stalls (debugger, window drag)
constexpr double kScreenshotFrameDt = 1.0 / 60.0; // deterministic frame time in --screenshot runs
constexpr double kFpsSmoothing = 0.5;          // time constant (s) of the FPS readout's moving average
constexpr int kPerfWarmupFrames = 10;          // frames ignored in the --screenshot timing summary

// Same curve as linearToSrgb() in shaders/common/tonemap.glsl.
float linearToSrgb(float c) {
    c = std::clamp(c, 0.0f, 1.0f);
    return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
}

void glfwErrorCallback(int code, const char* description) {
    std::fprintf(stderr, "[GLFW] error %d: %s\n", code, description);
}

struct GridVertex {
    glm::vec3 pos;
    glm::vec3 color;
};

} // namespace

App::App(AppOptions options) : options_(std::move(options)) {}

App::~App() { shutdown(); }

bool App::init() {
    glfwSetErrorCallback(glfwErrorCallback);
    if (!glfwInit()) return false;

    const bool capture = !options_.screenshotPath.empty();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
    glfwWindowHint(GLFW_COCOA_RETINA_FRAMEBUFFER, GLFW_TRUE);
    glfwWindowHint(GLFW_VISIBLE, capture ? GLFW_FALSE : GLFW_TRUE);

    window_ = glfwCreateWindow(options_.windowWidth, options_.windowHeight, "Lanterns", nullptr, nullptr);
    if (!window_) {
        std::fprintf(stderr, "Failed to create an OpenGL 4.1 core window\n");
        return false;
    }
    glfwMakeContextCurrent(window_);
    if (!gladLoadGL(glfwGetProcAddress)) {
        std::fprintf(stderr, "Failed to load OpenGL functions\n");
        return false;
    }
    std::printf("[GL] %s | %s | GLSL %s\n", glGetString(GL_VERSION), glGetString(GL_RENDERER),
                glGetString(GL_SHADING_LANGUAGE_VERSION));

    if (capture) params_.rendering.vsync = false;
    vsyncApplied_ = params_.rendering.vsync;
    glfwSwapInterval(vsyncApplied_ ? 1 : 0);

    // Our callbacks go in first; ImGui's backend chains to them.
    glfwSetWindowUserPointer(window_, this);
    glfwSetKeyCallback(window_, onKey);
    glfwSetScrollCallback(window_, onScroll);
    glfwSetWindowRefreshCallback(window_, onWindowRefresh);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::StyleColorsDark();
    ImGui_ImplGlfw_InitForOpenGL(window_, true);
    ImGui_ImplOpenGL3_Init("#version 410 core");
    imguiReady_ = true;

    shaders_ = std::make_unique<gfx::ShaderLibrary>();
    gridShader_ = &shaders_->create("debug_lines.vert", "debug_lines.frag");
    if (!gridShader_->valid()) return false;
    buildGrid();

    if (options_.referenceCamera) {
        applyReferenceCamera();
    } else {
        applyOrbitCamera();
    }

    glfwGetCursorPos(window_, &lastCursorX_, &lastCursorY_);
    return true;
}

void App::shutdown() {
    gridMesh_.reset();
    gridShader_ = nullptr;
    shaders_.reset();
    if (imguiReady_) {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
        imguiReady_ = false;
    }
    if (window_) {
        glfwDestroyWindow(window_);
        window_ = nullptr;
        glfwTerminate();
    }
}

void App::buildGrid() {
    const Params::Rendering& r = params_.rendering;
    const int half = static_cast<int>(std::round(r.gridExtent / r.gridSpacing));
    const float e = static_cast<float>(half) * r.gridSpacing;
    const glm::vec3 minor(0.10f), major(0.30f), xAxis(0.9f, 0.15f, 0.1f), zAxis(0.1f, 0.3f, 0.9f);

    std::vector<GridVertex> v;
    v.reserve(static_cast<size_t>(half * 2 + 1) * 4 + 2);
    for (int i = -half; i <= half; ++i) {
        const float c = static_cast<float>(i) * r.gridSpacing;
        const glm::vec3 color = (i % 10 == 0) ? major : minor;
        v.push_back({{c, 0.0f, -e}, i == 0 ? zAxis : color});
        v.push_back({{c, 0.0f, e}, i == 0 ? zAxis : color});
        v.push_back({{-e, 0.0f, c}, i == 0 ? xAxis : color});
        v.push_back({{e, 0.0f, c}, i == 0 ? xAxis : color});
    }
    const glm::vec3 yAxis(0.2f, 0.85f, 0.2f);
    v.push_back({{0.0f, 0.0f, 0.0f}, yAxis});
    v.push_back({{0.0f, 2.0f, 0.0f}, yAxis});

    gridMesh_ = std::make_unique<gfx::Mesh>();
    gridMesh_->create(GL_LINES, v.data(), v.size() * sizeof(GridVertex), sizeof(GridVertex),
                      {{0, 3, GL_FLOAT, GL_FALSE, offsetof(GridVertex, pos)},
                       {1, 3, GL_FLOAT, GL_FALSE, offsetof(GridVertex, color)}});
}

void App::applyReferenceCamera() {
    const Params::Camera& c = params_.camera;
    camera_.setFly(c.referencePos, glm::radians(c.referenceYawDeg), glm::radians(c.referencePitchDeg));
    params_.camera.fovDeg = c.referenceFovDeg;
}

void App::applyOrbitCamera() {
    const Params::Camera& c = params_.camera;
    camera_.setOrbit(c.orbitTarget, glm::radians(c.orbitYawDeg), glm::radians(c.orbitPitchDeg), c.orbitDistance);
}

int App::run() {
    if (!init()) return 1;

    const bool capture = !options_.screenshotPath.empty();
    int exitCode = 0;
    double last = glfwGetTime();
    double perfStart = 0.0;
    int frame = 0;

    while (!glfwWindowShouldClose(window_)) {
        const double now = glfwGetTime();
        const double realDt = now - last;
        last = now;
        if (capture && frame == kPerfWarmupFrames) perfStart = now;

        glfwPollEvents();
        processInput(static_cast<float>(realDt));
        advanceSimulation(capture ? kScreenshotFrameDt : std::min(realDt, kMaxFrameDt));
        updateFrameStats(realDt);

        if (params_.rendering.vsync != vsyncApplied_) {
            vsyncApplied_ = params_.rendering.vsync;
            glfwSwapInterval(vsyncApplied_ ? 1 : 0);
        }

        render();
        drawUi();

        ++frame;
        int fbW = 0, fbH = 0;
        glfwGetFramebufferSize(window_, &fbW, &fbH);
        if (screenshotRequested_) {
            screenshotRequested_ = false;
            glReadBuffer(GL_BACK);
            gfx::saveFramebufferPng(gfx::timestampedScreenshotPath(), fbW, fbH);
        }
        if (capture && frame >= options_.frames) {
            glFinish();
            const double end = glfwGetTime();
            const int timed = frame - kPerfWarmupFrames;
            if (timed > 0) {
                const double ms = (end - perfStart) * 1000.0 / timed;
                std::printf("[Perf] %d frames timed, avg %.3f ms/frame (%.1f FPS), framebuffer %dx%d\n", timed, ms,
                            1000.0 / ms, fbW, fbH);
            }
            std::printf("[Sim] %lld fixed steps, sim time %.3f s\n", stats_.totalSteps, stats_.simTime);
            glReadBuffer(GL_BACK);
            if (!gfx::saveFramebufferPng(options_.screenshotPath, fbW, fbH)) exitCode = 1;
            break;
        }
        glfwSwapBuffers(window_);
    }

    shutdown();
    return exitCode;
}

void App::processInput(float realDt) {
    const ImGuiIO& io = ImGui::GetIO();
    const Params::Camera& c = params_.camera;

    double x = 0.0, y = 0.0;
    glfwGetCursorPos(window_, &x, &y);
    const float dx = static_cast<float>(x - lastCursorX_);
    const float dy = static_cast<float>(y - lastCursorY_);
    lastCursorX_ = x;
    lastCursorY_ = y;

    const bool rightDown = glfwGetMouseButton(window_, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
    if (rightDown && !dragging_ && !io.WantCaptureMouse) dragging_ = true;
    if (!rightDown) dragging_ = false;
    if (dragging_) camera_.rotate(dx * c.lookSensitivity, -dy * c.lookSensitivity);

    if (pendingScroll_ != 0.0f) {
        if (camera_.mode() == gfx::CameraMode::Orbit) {
            camera_.zoom(pendingScroll_);
        } else {
            params_.camera.flySpeed =
                std::clamp(c.flySpeed * std::pow(c.scrollSpeedFactor, pendingScroll_), 0.5f, 200.0f);
        }
        pendingScroll_ = 0.0f;
    }

    if (camera_.mode() == gfx::CameraMode::Fly && !io.WantCaptureKeyboard) {
        auto down = [this](int key) { return glfwGetKey(window_, key) == GLFW_PRESS ? 1.0f : 0.0f; };
        glm::vec3 move(down(GLFW_KEY_D) - down(GLFW_KEY_A), down(GLFW_KEY_E) - down(GLFW_KEY_Q),
                       down(GLFW_KEY_W) - down(GLFW_KEY_S));
        if (move != glm::vec3(0.0f)) {
            const bool boost = down(GLFW_KEY_LEFT_SHIFT) > 0.0f || down(GLFW_KEY_RIGHT_SHIFT) > 0.0f;
            const float speed = c.flySpeed * (boost ? c.flyBoost : 1.0f);
            camera_.moveLocal(glm::normalize(move) * speed * realDt);
        }
    }
}

void App::advanceSimulation(double frameDt) {
    stats_.substeps = 0;
    stats_.simMs = 0.0f;
    if (params_.scene.paused) return;

    accumulator_ += frameDt * static_cast<double>(params_.scene.timeScale);
    const double t0 = glfwGetTime();
    while (accumulator_ >= kFixedDt && stats_.substeps < kMaxSubsteps) {
        stepSimulation(kFixedDt);
        accumulator_ -= kFixedDt;
        ++stats_.substeps;
    }
    // Too far behind: drop the backlog instead of spiralling.
    if (accumulator_ >= kFixedDt) accumulator_ = 0.0;
    stats_.simMs = static_cast<float>((glfwGetTime() - t0) * 1000.0);
}

void App::stepSimulation(double dt) {
    stats_.simTime += dt;
    ++stats_.totalSteps;
}

void App::updateFrameStats(double realDt) {
    stats_.frameMs = static_cast<float>(realDt * 1000.0);
    stats_.push(stats_.frameMs);
    if (smoothedFrameDt_ <= 0.0) {
        smoothedFrameDt_ = realDt;
    } else {
        smoothedFrameDt_ += (realDt - smoothedFrameDt_) * (1.0 - std::exp(-realDt / kFpsSmoothing));
    }
    stats_.fps = smoothedFrameDt_ > 0.0 ? static_cast<float>(1.0 / smoothedFrameDt_) : 0.0f;
    glfwGetFramebufferSize(window_, &stats_.framebufferW, &stats_.framebufferH);
    glfwGetWindowSize(window_, &stats_.windowW, &stats_.windowH);
}

void App::render() {
    const int fbW = stats_.framebufferW;
    const int fbH = stats_.framebufferH;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, fbW, fbH);

    const glm::vec3& cc = params_.rendering.clearColor;
    glClearColor(linearToSrgb(cc.r), linearToSrgb(cc.g), linearToSrgb(cc.b), 1.0f);
    GL_CHECK(glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT));
    if (fbW <= 0 || fbH <= 0) return; // minimized

    const Params::Camera& c = params_.camera;
    camera_.setPerspective(c.fovDeg, static_cast<float>(fbW) / static_cast<float>(fbH), c.nearZ, c.farZ);

    if (params_.rendering.showGrid && gridShader_->valid()) {
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        gridShader_->use();
        gridShader_->set("uViewProj", camera_.projection() * camera_.view());
        gridShader_->set("uCameraPos", camera_.position());
        gridShader_->set("uFadeDistance", params_.rendering.gridFadeDistance);
        gridMesh_->draw();
        glDisable(GL_BLEND);
        glDisable(GL_DEPTH_TEST);
    }
}

void App::drawUi() {
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();

    UiActions actions;
    if (showUi_) ui_.draw(params_, stats_, camera_, shaderStatus_, actions);

    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    handleUiActions(actions);
}

void App::handleUiActions(const UiActions& a) {
    if (a.reloadShaders) {
        shaders_->reloadAll();
        shaderStatus_ = shaders_->lastReport();
    }
    if (a.referenceCamera) applyReferenceCamera();
    if (a.resetOrbitCamera) applyOrbitCamera();
    if (a.toggleCameraMode) {
        camera_.setMode(camera_.mode() == gfx::CameraMode::Orbit ? gfx::CameraMode::Fly : gfx::CameraMode::Orbit);
    }
    if (a.saveScreenshot) screenshotRequested_ = true;
}

void App::onKey(GLFWwindow* window, int key, int /*scancode*/, int action, int /*mods*/) {
    if (action != GLFW_PRESS) return;
    App* app = static_cast<App*>(glfwGetWindowUserPointer(window));
    const bool uiTyping = app->imguiReady_ && ImGui::GetIO().WantCaptureKeyboard;

    UiActions a;
    switch (key) {
    case GLFW_KEY_ESCAPE: glfwSetWindowShouldClose(window, GLFW_TRUE); break;
    case GLFW_KEY_F1: app->showUi_ = !app->showUi_; break;
    case GLFW_KEY_F5: a.reloadShaders = true; break;
    case GLFW_KEY_F12: a.saveScreenshot = true; break;
    case GLFW_KEY_SPACE:
        if (!uiTyping) app->params_.scene.paused = !app->params_.scene.paused;
        break;
    case GLFW_KEY_1:
        if (!uiTyping) a.referenceCamera = true;
        break;
    default: break;
    }
    app->handleUiActions(a);
}

// macOS blocks glfwPollEvents during a live resize; redraw here so the content tracks the new size.
void App::onWindowRefresh(GLFWwindow* window) {
    App* app = static_cast<App*>(glfwGetWindowUserPointer(window));
    if (!app->imguiReady_ || !app->gridMesh_) return;
    glfwGetFramebufferSize(window, &app->stats_.framebufferW, &app->stats_.framebufferH);
    glfwGetWindowSize(window, &app->stats_.windowW, &app->stats_.windowH);
    app->render();
    app->drawUi();
    glfwSwapBuffers(window);
}

void App::onScroll(GLFWwindow* window, double /*dx*/, double dy) {
    App* app = static_cast<App*>(glfwGetWindowUserPointer(window));
    if (app->imguiReady_ && ImGui::GetIO().WantCaptureMouse) return;
    app->pendingScroll_ += static_cast<float>(dy);
}
