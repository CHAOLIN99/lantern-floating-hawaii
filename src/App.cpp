#include "App.h"

#include "gfx/GLPlatform.h"
#include "gfx/Screenshot.h"
#include "ui/UiTest.h"
#include "gfx/Shader.h"
#include "platform/PageHooks.h"
#include "render/LanternRenderer.h"
#include "sim/LanternShape.h"

#include <GLFW/glfw3.h>
#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#endif
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace {

constexpr double kMaxFrameDt = 0.25;           // clamp long stalls (debugger, window drag)
constexpr double kScreenshotFrameDt = 1.0 / 60.0; // deterministic frame time in --screenshot runs
constexpr double kFpsSmoothing = 0.5;          // time constant (s) of the FPS readout's moving average
constexpr int kPerfWarmupFrames = 10;          // frames ignored in the --screenshot timing summary
constexpr int kParticleRampFrames = 120;       // --screenshot particle stats skip 2 s (lanterns fade in, flames ramp up)
constexpr float kFollowPickAhead = 6.0f;       // m: the follow camera picks the lantern nearest this far ahead

constexpr glm::ivec2 kRippleCheckShift{48, 0}; // texels: forces a whole-cell field re-center

bool isCaptureMode(const AppOptions& o) {
    return !o.screenshotPath.empty() || !o.demoPath.empty() || !o.seriesPrefix.empty();
}

// Format series output: 0 → _t0.png, 0.1 → _t01.png, 0.5 → _t05.png, 1.2 → _t12.png.
std::string seriesFramePath(const std::string& prefix, float t) {
    const int tenths = static_cast<int>(std::lround(static_cast<double>(t) * 10.0));
    if (tenths <= 0) return prefix + "_t0.png";
    if (tenths < 10) return prefix + "_t0" + std::to_string(tenths) + ".png";
    return prefix + "_t" + std::to_string(tenths) + ".png";
}

void glfwErrorCallback(int code, const char* description) {
    std::fprintf(stderr, "[GLFW] error %d: %s\n", code, description);
}

} // namespace

App::App(AppOptions options) : options_(std::move(options)) {}

App::~App() { shutdown(); }

bool App::init() {
    glfwSetErrorCallback(glfwErrorCallback);
    if (!glfwInit()) return false;

    const bool capture = isCaptureMode(options_);
    if constexpr (gfx::kWebGL) {
        glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_ES_API); // WebGL 2 = OpenGL ES 3.0
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
    } else {
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
        glfwWindowHint(GLFW_COCOA_RETINA_FRAMEBUFFER, GLFW_TRUE);
    }
    glfwWindowHint(GLFW_VISIBLE, capture || options_.uiTest ? GLFW_FALSE : GLFW_TRUE);

    // On the web a window title would replace the page's own title (the GLFW port sets document.title).
    window_ = glfwCreateWindow(options_.windowWidth, options_.windowHeight, gfx::kWebGL ? nullptr : "Lanterns",
                               nullptr, nullptr);
    if (!window_) {
        std::fprintf(stderr, "Failed to create an %s window\n", gfx::kWebGL ? "WebGL 2" : "OpenGL 4.1 core");
        return false;
    }
    if (!options_.canvasContainer.empty() &&
        !platform::fitCanvasToContainer(window_, options_.canvasContainer.c_str())) {
        std::fprintf(stderr, "No page element matches --canvas-container '%s'\n", options_.canvasContainer.c_str());
        return false;
    }
    platform::letTabLeaveCanvas();
    platform::attachPageControls(params_, camera_);
    glfwMakeContextCurrent(window_);
    if (!gladLoadGL(glfwGetProcAddress)) {
        std::fprintf(stderr, "Failed to load OpenGL functions\n");
        return false;
    }
    std::printf("[GL] %s | %s | GLSL %s\n", glGetString(GL_VERSION), glGetString(GL_RENDERER),
                glGetString(GL_SHADING_LANGUAGE_VERSION));
    if (std::string missing; !gfx::checkWebGlExtensions(missing)) {
        std::fprintf(stderr, "This browser's WebGL 2 lacks required extensions: %s\n", missing.c_str());
        return false;
    }

    if (capture) params_.rendering.vsync = false;
    if (options_.lanternCount > 0) params_.lanterns.count = options_.lanternCount;
    if (options_.lanternSeed > 0) params_.lanterns.seed = static_cast<unsigned>(options_.lanternSeed);
    if (options_.flowArrows) params_.flow.showArrows = true;
    if (options_.trails) params_.flow.showTrails = true;
    if (options_.noFire) params_.fire.enabled = false;
    if (options_.noSmoke) params_.smoke.enabled = false;
    if (options_.noReflection) params_.reflection.enabled = false;
    if (options_.noRipples) params_.ripples.enabled = false;
    if (options_.lightCount >= 0) params_.lights.count = options_.lightCount;
    vsyncApplied_ = params_.rendering.vsync;
    if constexpr (!gfx::kWebGL) glfwSwapInterval(vsyncApplied_ ? 1 : 0);

    // Our callbacks go in first; ImGui's backend chains to them.
    glfwSetWindowUserPointer(window_, this);
    glfwSetKeyCallback(window_, onKey);
    glfwSetScrollCallback(window_, onScroll);
    if constexpr (!gfx::kWebGL) glfwSetWindowRefreshCallback(window_, onWindowRefresh); // see onWindowRefresh

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    {
        int fbW = 0, fbH = 0, winW = 0, winH = 0;
        glfwGetFramebufferSize(window_, &fbW, &fbH);
        glfwGetWindowSize(window_, &winW, &winH);
        DebugUI::setupStyle(winW > 0 ? static_cast<float>(fbW) / static_cast<float>(winW) : 1.0f);
    }
    ImGui_ImplGlfw_InitForOpenGL(window_, true);
    ImGui_ImplOpenGL3_Init(gfx::imguiGlslVersion());
    imguiReady_ = true;

    shaders_ = std::make_unique<gfx::ShaderLibrary>();
    ripples_ = std::make_unique<sim::RippleSim>();
    if (!ripples_->init(*shaders_)) {
        std::fprintf(stderr, "Failed to initialize the ripple simulation (see shader errors above)\n");
        return false;
    }
    renderer_ = std::make_unique<render::Renderer>();
    if (!renderer_->init(*shaders_, params_)) {
        std::fprintf(stderr, "Failed to initialize the renderer (see shader errors above)\n");
        return false;
    }

    showUi_ = !options_.hideUi;
    if (options_.uiTest) {
        panelOpen_ = true; // the test walks every tab of the panel
        // A still scene, so a control's effect on the picture can be told from motion.
        params_.scene.paused = true;
        params_.rendering.vsync = false;
        uiTest_ = std::make_unique<UiTest>(params_);
    }
    if (!options_.demoPath.empty()) {
        // The demo script owns the camera from the first frame.
        applyReferenceCamera();
    } else {
        switch (options_.camera) {
        case StartCamera::Reference: applyReferenceCamera(); break;
        case StartCamera::High: applyHighCamera(); break;
        case StartCamera::Orbit: applyOrbitCamera(); break;
        case StartCamera::Lantern:
            applyReferenceCamera();
            applyFollowCamera();
            break;
        }
    }

    glfwGetCursorPos(window_, &lastCursorX_, &lastCursorY_);
    return true;
}

void App::shutdown() {
    platform::detachPageControls(); // the page must not keep pointers into this App
    uiTest_.reset(); // stops its worker before the ImGui context goes
    renderer_.reset();
    ripples_.reset();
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

void App::applyReferenceCamera() {
    following_ = false;
    const Params::Camera& c = params_.camera;
    camera_.setFly(c.referencePos, glm::radians(c.referenceYawDeg), glm::radians(c.referencePitchDeg));
    params_.camera.fovDeg = c.referenceFovDeg;
}

void App::applyOrbitCamera() {
    following_ = false;
    const Params::Camera& c = params_.camera;
    camera_.setOrbit(c.orbitTarget, glm::radians(c.orbitYawDeg), glm::radians(c.orbitPitchDeg), c.orbitDistance);
}

void App::applyHighCamera() {
    following_ = false;
    const Params::Camera& c = params_.camera;
    camera_.setOrbit(c.highTarget, glm::radians(c.highYawDeg), glm::radians(c.highPitchDeg), c.highDistance);
}

// Starts following a lantern; the lantern is picked on the next updateFollowCamera().
void App::applyFollowCamera() {
    following_ = true;
    followIndex_ = -1;
    followSeed_ = 0;
}

// Orbit target on the followed lantern's body center. Picks a new lantern (fully faded in, nearest
// to a point a few meters ahead of the camera) when there is none or the old one is recycling.
void App::updateFollowCamera() {
    if (!following_) return;
    const std::vector<sim::Lantern>& ls = lanterns_.lanterns();
    const bool valid = followIndex_ >= 0 && static_cast<size_t>(followIndex_) < ls.size() &&
                       ls[static_cast<size_t>(followIndex_)].seed == followSeed_ &&
                       !ls[static_cast<size_t>(followIndex_)].recycling;
    if (!valid) {
        const glm::vec3 eye = camera_.position();
        glm::vec3 fwd = camera_.forward();
        fwd.y = 0.0f;
        fwd = glm::length(fwd) > 1e-4f ? glm::normalize(fwd) : glm::vec3(0.0f, 0.0f, -1.0f);
        const glm::vec3 pick = eye + fwd * kFollowPickAhead;
        followIndex_ = -1;
        float best = 0.0f;
        for (size_t i = 0; i < ls.size(); ++i) {
            if (ls[i].recycling || ls[i].fade < 1.0f) continue;
            const glm::vec2 d(ls[i].pos.x - pick.x, ls[i].pos.z - pick.z);
            if (followIndex_ < 0 || glm::dot(d, d) < best) {
                best = glm::dot(d, d);
                followIndex_ = static_cast<int>(i);
            }
        }
        if (followIndex_ < 0) return;
        followSeed_ = ls[static_cast<size_t>(followIndex_)].seed;
        const Params::Camera& c = params_.camera;
        camera_.setOrbit(glm::vec3(0.0f), glm::radians(c.followYawDeg), glm::radians(c.followPitchDeg),
                         c.followDistance);
    }
    namespace shape = sim::lantern_shape;
    const sim::Lantern& l = ls[static_cast<size_t>(followIndex_)];
    const glm::vec4 center(0.0f, shape::kFloatHeight + 0.5f * shape::kBodyHeight, 0.0f, 1.0f);
    camera_.setTarget(glm::vec3(sim::lanternModel(l) * center));
}

int App::run() {
    if (!init()) return 1;
    if (uiTest_) uiTest_->start();

    RunLoop& L = loop_;
    L.demo = !options_.demoPath.empty();
    L.screenshot = !options_.screenshotPath.empty();
    L.series = !options_.seriesPrefix.empty();
    L.capture = isCaptureMode(options_);
    L.last = glfwGetTime();
    L.captureDt = L.demo ? (1.0 / DemoDirector::kFps) : kScreenshotFrameDt;

    L.seriesTimes = options_.seriesTimes;
    if (L.series && L.seriesTimes.empty()) L.seriesTimes = {0.0f, 0.1f, 0.2f, 0.5f};
    std::sort(L.seriesTimes.begin(), L.seriesTimes.end());
    if (L.series) {
        for (size_t i = 1; i < L.seriesTimes.size(); ++i) {
            const std::string path = seriesFramePath(options_.seriesPrefix, L.seriesTimes[i]);
            if (path == seriesFramePath(options_.seriesPrefix, L.seriesTimes[i - 1])) {
                std::fprintf(stderr, "[Series] times %.3f and %.3f both map to %s (names use 0.1 s steps)\n",
                             L.seriesTimes[i - 1], L.seriesTimes[i], path.c_str());
                shutdown();
                return 2;
            }
        }
        // Ensure the run lasts through the last series time (+ a few frames).
        if (!L.seriesTimes.empty()) {
            const int need = static_cast<int>(std::ceil(static_cast<double>(L.seriesTimes.back()) / L.captureDt)) +
                             kPerfWarmupFrames + 5;
            if (options_.frames < need) options_.frames = need;
        }
    }
    // Series-only capture still needs a frame budget to exit.
    L.timedCapture = L.screenshot || L.series;

#ifdef __EMSCRIPTEN__
    // The browser owns the loop: frame() runs once per requestAnimationFrame. This call does not
    // return (the C++ stack, and this App, stay alive while the page runs).
    emscripten_set_main_loop_arg(
        [](void* self) {
            App* app = static_cast<App*>(self);
            if (!app->frame()) {
                emscripten_cancel_main_loop();
                app->demo_.end();
                app->shutdown();
                // A page has no process exit code; report it where tests can read it.
                std::printf("[Exit] code %d\n", app->loop_.exitCode);
                platform::reportExit(app->loop_.exitCode);
            }
        },
        this, 0, true);
#endif
    while (!glfwWindowShouldClose(window_) && frame()) {
    }

    demo_.end();
    shutdown();
    return L.exitCode;
}

bool App::frame() {
    RunLoop& L = loop_;
    const bool demo = L.demo;
    const bool capture = L.capture;
    const bool timedCapture = L.timedCapture;

    const double now = glfwGetTime();
    const double realDt = now - L.last;
    L.last = now;
    if (capture && L.frame == kPerfWarmupFrames) L.perfStart = now;

    glfwPollEvents();
    if (!demo && !uiTest_) processInput(static_cast<float>(realDt));

    if (demo) {
        // Script camera / params / splats before the sim and ripple step so this frame sees them.
        demoSplats_.clear();
        demo_.tick(camera_, params_, showUi_, demoSplats_);
        const Params::Ripples& rp = params_.ripples;
        for (const glm::vec2& xz : demoSplats_)
            ripples_->addSplat(xz, rp.mouseSplatRadius, -std::max(rp.mouseSplatDepth, 0.03f));
        following_ = false;
    }

    updateWaves();
    // Collect the previous frame's ripple readback (one frame late), then lanterns + LOD +
    // fire/smoke, then step the ripple field with this frame's lantern velocities and mouse splats.
    const bool waitReadback = capture;
    ripples_->collectReadback(params_.ripples, waitReadback);
    const glm::vec3 cam = camera_.position();
    lanterns_.sync(params_, waves_, flow_, ripples_->heights(), static_cast<float>(stats_.simTime),
                   glm::vec2(cam.x, cam.z));
    lod_.sync(lanterns_, params_, cam);
    fire_.sync(particles_, params_);
    if (timedCapture && options_.waveCheck && L.frame == options_.frames - 1) renderer_->requestWaveCheck();
    if (timedCapture && options_.flowCheck && L.frame == options_.frames - 1) renderer_->requestFlowCheck();
    if (!demo && (options_.autoSplat || options_.rippleCheck) && !autoSplatDone_ && L.frame >= kPerfWarmupFrames) {
        queueAutoSplat();
        autoSplatDone_ = true;
    }
    advanceSimulation(capture ? L.captureDt : std::min(realDt, kMaxFrameDt));
    ripples_->update(params_.ripples, lanterns_, cam, camera_.forward(), stats_.substeps,
                    static_cast<float>(kFixedDt));
    if (timedCapture && options_.rippleCheck && L.frame == options_.frames - 1) {
        // Force a whole-cell re-center through the same path a camera move uses.
        rippleCheck_ = ripples_->checkShift(kRippleCheckShift);
    }
    if (!demo) updateFollowCamera();
    updateFrameStats(realDt);

    // In the browser, requestAnimationFrame paces the frames; there is no swap interval to set.
    if (!gfx::kWebGL && params_.rendering.vsync != vsyncApplied_) {
        vsyncApplied_ = params_.rendering.vsync;
        glfwSwapInterval(vsyncApplied_ ? 1 : 0);
    }

    render();
    drawUi();
    if (uiTest_ && uiTest_->finished()) {
        L.exitCode = uiTest_->exitCode();
        return false;
    }
    if (timedCapture && L.frame >= std::max(kPerfWarmupFrames, kParticleRampFrames)) {
        const sim::LanternStats& ls = lanterns_.stats();
        particleRun_.add(particles_.alive(), stats_.fireMs, stats_.smokeMs, stats_.particlePrepareMs,
                         fire_.stats(), smoke_.stats(), ls.flickerMin, ls.flickerMax);
    }

    ++L.frame;
    int fbW = 0, fbH = 0;
    glfwGetFramebufferSize(window_, &fbW, &fbH);
    if (screenshotRequested_) {
        screenshotRequested_ = false;
        glReadBuffer(GL_BACK);
        gfx::saveFramebufferPng(gfx::timestampedScreenshotPath(), fbW, fbH);
    }

    // Motion / series frames: save once each requested sim time is reached.
    if (L.series && L.seriesNext < L.seriesTimes.size()) {
        const float simT = static_cast<float>(stats_.simTime);
        while (L.seriesNext < L.seriesTimes.size() && simT + 1e-4f >= L.seriesTimes[L.seriesNext]) {
            const std::string path = seriesFramePath(options_.seriesPrefix, L.seriesTimes[L.seriesNext]);
            glReadBuffer(GL_BACK);
            if (!gfx::saveFramebufferPng(path, fbW, fbH)) {
                std::fprintf(stderr, "[Series] failed to save %s\n", path.c_str());
                L.exitCode = 1;
            } else {
                std::printf("[Series] saved %s at sim t = %.3f s\n", path.c_str(), simT);
            }
            ++L.seriesNext;
        }
    }

    if (demo) {
        if (!L.demoStarted) {
            std::filesystem::path out(options_.demoPath);
            if (out.has_parent_path()) {
                std::error_code ec;
                std::filesystem::create_directories(out.parent_path(), ec);
            }
            if (!demo_.begin(options_.demoPath, fbW, fbH)) {
                L.exitCode = 1;
                return false;
            }
            L.demoStarted = true;
        }
        glReadBuffer(GL_BACK);
        if (!gfx::readFramebufferRgb(fbW, fbH, demoRgb_) || !demo_.writeFrame(demoRgb_.data(), fbW, fbH)) {
            L.exitCode = 1;
            return false;
        }
        // Stop after the last encoded frame (tick returns false once frameIndex == totalFrames).
        if (demo_.frameIndex() >= demo_.totalFrames()) {
            if (!demo_.end()) L.exitCode = 1;
            if (const int rc = printSummary(L.perfStart, L.frame, fbW, fbH); rc != 0) L.exitCode = rc;
            return false;
        }
    } else if (timedCapture && L.frame >= options_.frames) {
        if (const int rc = printSummary(L.perfStart, L.frame, fbW, fbH); rc != 0) L.exitCode = rc;
        glReadBuffer(GL_BACK);
        if (L.screenshot) {
            if (!gfx::saveFramebufferPng(options_.screenshotPath, fbW, fbH)) L.exitCode = 1;
        }
        return false;
    }
    if constexpr (!gfx::kWebGL) glfwSwapBuffers(window_); // the browser presents after each frame
    return true;
}

int App::printSummary(double perfStart, int frame, int fbW, int fbH) {
    int exitCode = 0;
    glFinish();
    const double end = glfwGetTime();
    const int timed = frame - kPerfWarmupFrames;
    if (timed > 0) {
        const double ms = (end - perfStart) * 1000.0 / timed;
        if (stats_.sceneW != fbW || stats_.sceneH != fbH) {
            std::printf("[Perf] %d frames timed, avg %.3f ms/frame (%.1f FPS), framebuffer %dx%d, scene %dx%d\n",
                        timed, ms, 1000.0 / ms, fbW, fbH, stats_.sceneW, stats_.sceneH);
        } else {
            std::printf("[Perf] %d frames timed, avg %.3f ms/frame (%.1f FPS), framebuffer %dx%d\n", timed, ms,
                        1000.0 / ms, fbW, fbH);
        }
    }
    const render::RenderStats& rs = renderer_->stats();
    if (gfx::gpuTimersAvailable()) {
        std::printf("[GPU] reflection %.3f ms, scene %.3f ms, post %.3f ms, ripples %.3f ms, %d draw calls\n",
                    rs.reflectionGpuMs, rs.sceneGpuMs, rs.postGpuMs, ripples_->stats().gpuMs, rs.drawCalls);
    } else {
        std::printf("[GPU] timings n/a (no timer queries), %d draw calls\n", rs.drawCalls);
    }
    const Params::Reflection& refl = params_.reflection;
    std::printf("[Reflection] %s; target %dx%d, clip at y = -%.2f m, distortion (%.3f, %.3f), blur (%.1f, %.1f) "
                "texels, strength %.2f\n",
                refl.enabled ? "on" : "off", rs.reflectionWidth, rs.reflectionHeight, refl.clipOffset, refl.distortH,
                refl.distortV, refl.blurH, refl.blurV, refl.strength);
    const render::LightStats& lt = renderer_->lightStats();
    std::printf("[Lights] %d active of %d (%d candidates); nearest %.2f m, farthest %.2f m, first left out at %.2f m; "
                "selection weight sum %.2f; mean intensity %.3f; glow of the lit lanterns %.3f .. %.3f\n",
                lt.active, params_.lights.count, lt.candidates, lt.nearest, lt.farthest, lt.cutoff, lt.weightSum,
                lt.meanIntensity, lt.minFlicker, lt.maxFlicker);
    std::printf("[Sim] %lld fixed steps, sim time %.3f s\n", stats_.totalSteps, stats_.simTime);
    std::printf("[Water] grid %d vertices, %d triangles; %zu waves, sum(Q k A) = %.3f\n", rs.waterVertices,
                rs.waterTriangles, waves_.waves().size(), waves_.steepnessSum());
    const sim::LanternStats& ls = lanterns_.stats();
    std::printf("[Lanterns] %d (%d drawn, %d fading in, %d recycling), %lld respawned; by distance "
                "<20 m: %d, 20-80 m: %d, >80 m: %d; step %.3f ms\n",
                ls.count, rs.lanternInstances, ls.fadingIn, ls.recycling, ls.respawns, ls.bands[0], ls.bands[1],
                ls.bands[2], ls.stepMs);
    std::printf("[Lanterns] %lld contact pair-steps resolved; overlaps now %d (max %.2f mm), worst over run %.2f mm "
                "in %lld steps; drift %.4f m/s; tilt mean %.2f max %.2f deg; rms vy %.4f m/s; "
                "mean |y - target| %.2f mm\n",
                ls.contactsEver, ls.overlapPairs, ls.maxOverlap * 1000.0f, ls.maxOverlapEver * 1000.0f,
                ls.overlapStepsEver, ls.meanDriftAlong, ls.meanTiltDeg, ls.maxTiltDeg, ls.rmsVelY,
                ls.meanSurfaceGap * 1000.0f);
    const glm::vec2 stokes = flow_.stokes();
    std::printf("[Flow] uniform %.4f m/s (drift %.3f + Stokes (%.4f, %.4f) x %.2f); swirl %.3f m/s rms; lanterns: "
                "|v - uniform| rms %.4f m/s, yaw rate mean %.2f max %.2f deg/s; %d arrows drawn\n",
                glm::length(flow_.uniformVelocity()), params_.flow.driftSpeed, stokes.x, stokes.y,
                params_.flow.stokesMultiplier, params_.flow.curlStrength, ls.swirlRms, ls.meanYawRateDeg,
                ls.maxYawRateDeg, rs.flowArrows);
    std::printf("[Spacing] nearest-neighbour mean: all %.3f m (start %.3f m at t = %.2f s, ratio now %.3f, "
                "min %.3f, max %.3f); <%.0f m ahead %.3f m (start %.3f m, ratio min %.3f, max %.3f)\n",
                ls.nnMean, ls.nnStart, ls.nnStartTime, ls.nnStart > 0.0f ? ls.nnMean / ls.nnStart : 0.0f,
                ls.nnRatioMin, ls.nnRatioMax, sim::LanternStats::kBandEdges[1], ls.nnMeanNear, ls.nnStartNear,
                ls.nnNearRatioMin, ls.nnNearRatioMax);
    const ParticleRunStats& pr = particleRun_;
    const fx::FireStats& fs = fire_.stats();
    const double runFrames = std::max(pr.frames, 1);
    const fx::LodStats& lodS = lod_.stats();
    std::printf("[LOD] near %d (target %d), mid %d (target %d), far %d (target %d); blend %.2f s; "
                "fire sprites %d, smoke sprites %d, far glow %d\n",
                lodS.nearCount, lodS.targetNear, lodS.midCount, lodS.targetMid, lodS.farCount, lodS.targetFar,
                params_.lod.blendTime, rs.fireInstances, rs.smokeInstances, rs.farGlowInstances);
    std::printf("[Fire] %s; %d particles alive (capacity %d), over %d frames after the first 2 s min %d, mean %.0f, max %d; "
                "%d lanterns burning, %d fire sprites drawn; emitted %lld, dropped %lld, contained (culled) %lld; "
                "fire sim %.3f ms/frame, sprite upload %.3f ms/frame\n",
                params_.fire.enabled ? "on" : "off", particles_.alive(), particles_.capacity(), pr.frames,
                pr.minAlive, pr.sumAlive / runFrames, pr.maxAlive, fs.burning, rs.fireInstances,
                particles_.emitted(), particles_.dropped(), particles_.culled(), pr.sumFireStepMs / runFrames,
                pr.sumPrepareMs / runFrames);
    std::printf("[Fire] containment: max sprite reach over the run %.3f of the inner half-width, %.3f of the "
                "paper top (<= 1 is inside)\n",
                pr.maxReachSide, pr.maxReachTop);
    const fx::SmokeStats& ss = smoke_.stats();
    std::printf("[Smoke] %s; %d smoke alive now, over run min %d mean %.0f max %d; %d lanterns emitting; "
                "sim %.3f ms/frame\n",
                params_.smoke.enabled ? "on" : "off", ss.alive, pr.minSmoke, pr.sumSmoke / runFrames, pr.maxSmoke,
                ss.emitting, pr.sumSmokeStepMs / runFrames);
    std::printf("[Flicker] now mean %.3f, min %.3f, max %.3f; over the run min %.3f, max %.3f; %d lanterns in a "
                "gust now, %lld gusts so far\n",
                ls.flickerMean, ls.flickerMin, ls.flickerMax, pr.flickerMin, pr.flickerMax, ls.gustsActive,
                ls.gustsEver);
    const sim::RippleStats& rsRipple = ripples_->stats();
    std::printf("[Ripples] %s; iWave g = %.2f m/s^2, α = %.2f /s, capillary = %.3f m; "
                "ω_max·dt = %.3f%s; c_ref = %.2f m/s; GPU %.3f ms; %lld steps; "
                "lantern splats this frame %d; mouse splats %lld; recenters %d; "
                "readback max |h| %.4f m (full-res %.4f m); feed lanterns %s\n",
                params_.ripples.enabled ? "on" : "off", params_.ripples.gravity, params_.ripples.alpha,
                params_.ripples.capillaryLength, rsRipple.courant, rsRipple.limited ? " (soft limit)" : "",
                rsRipple.speed, rsRipple.gpuMs, rsRipple.stepsEver, rsRipple.lanternSplats, rsRipple.mouseSplatsEver,
                rsRipple.recenters, rsRipple.maxAbs, ripples_->readMaxAbs(),
                params_.ripples.feedLanterns ? "on" : "off");
    if (options_.rippleCheck) {
        const sim::RippleShiftCheck& c = rippleCheck_;
        std::printf("[RippleCheck] %s: shift (%d, %d) texels; copy error %.2e m, exposed %.2e m, "
                    "visible surface error %.2e m over %d points (tolerance %.0e); max |h| before %.4f m\n",
                    c.passed() ? "PASS" : "FAIL", c.shift.x, c.shift.y, c.maxCopyError, c.maxExposed,
                    c.maxVisibleError, c.visiblePoints, sim::RippleShiftCheck::kTolerance, c.maxAbsBefore);
        if (!c.passed()) exitCode = 5;
    }
    if (options_.waveCheck) {
        const render::WaveCheckResult& w = renderer_->waveCheckResult();
        std::printf("[WaveCheck] %s: %d points, CPU vs GPU max %.2e m; vs rendered mesh: %d covered, "
                    "max %.4f m, mean %.4f m; search residual max %.2e m\n",
                    w.passed() ? "PASS" : "FAIL", w.points, w.maxGpuError, w.meshPoints, w.maxMeshError,
                    w.meanMeshError, w.maxResidual);
        if (!w.passed()) exitCode = 3;
    }
    if (options_.flowCheck) {
        const render::FlowCheckResult& f = renderer_->flowCheckResult();
        std::printf("[FlowCheck] %s: %d points, CPU vs GPU current max error %.2e m/s (tolerance %.0e), "
                    "max speed %.3f m/s\n",
                    f.passed() ? "PASS" : "FAIL", f.points, f.maxError, render::FlowCheckResult::kTolerance,
                    f.maxSpeed);
        if (!f.passed()) exitCode = 4;
    }
    return exitCode;
}

void ParticleRunStats::add(int alive, double fireMs, double smokeMs, double prepareMs, const fx::FireStats& fire,
                           const fx::SmokeStats& smoke, float fMin, float fMax) {
    minAlive = frames == 0 ? alive : std::min(minAlive, alive);
    maxAlive = std::max(maxAlive, alive);
    sumAlive += alive;
    sumFireStepMs += fireMs;
    sumSmokeStepMs += smokeMs;
    sumPrepareMs += prepareMs;
    minSmoke = frames == 0 ? smoke.alive : std::min(minSmoke, smoke.alive);
    maxSmoke = std::max(maxSmoke, smoke.alive);
    sumSmoke += smoke.alive;
    maxReachSide = std::max(maxReachSide, fire.maxReachSide);
    maxReachTop = std::max(maxReachTop, fire.maxReachTop);
    flickerMin = std::min(flickerMin, fMin);
    flickerMax = std::max(flickerMax, fMax);
    ++frames;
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

    // Left click on the water (y = 0 plane) drops a ripple splat.
    const bool leftDown = glfwGetMouseButton(window_, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
    if (leftDown && !leftWasDown_ && !io.WantCaptureMouse && params_.ripples.enabled) {
        queueMouseSplat(static_cast<float>(x), static_cast<float>(y));
    }
    leftWasDown_ = leftDown;
}

void App::queueMouseSplat(float cursorX, float cursorY) {
    int winW = 0, winH = 0;
    glfwGetWindowSize(window_, &winW, &winH);
    if (winW <= 0 || winH <= 0) return;
    const float ndcX = 2.0f * cursorX / static_cast<float>(winW) - 1.0f;
    const float ndcY = 1.0f - 2.0f * cursorY / static_cast<float>(winH);
    const glm::mat4 inv = glm::inverse(camera_.projection() * camera_.view());
    const glm::vec4 nearH = inv * glm::vec4(ndcX, ndcY, -1.0f, 1.0f);
    const glm::vec4 farH = inv * glm::vec4(ndcX, ndcY, 1.0f, 1.0f);
    const glm::vec3 nearP = glm::vec3(nearH) / nearH.w;
    const glm::vec3 farP = glm::vec3(farH) / farH.w;
    const glm::vec3 dir = farP - nearP;
    if (std::fabs(dir.y) < 1e-6f) return;
    const float t = -nearP.y / dir.y;
    if (t < 0.0f || t > 1.0f) return;
    const glm::vec3 hit = nearP + dir * t;
    const Params::Ripples& p = params_.ripples;
    ripples_->addSplat(glm::vec2(hit.x, hit.z), p.mouseSplatRadius, -p.mouseSplatDepth);
}

void App::queueAutoSplat() {
    // Drop a mouse-sized splat at the same point the ripple field centers on (ahead of the camera
    // along the ground heading). The high orbit target is tens of meters away and sits outside the
    // 32 m field, so aiming at the target would silently skip the splat.
    glm::vec3 fwd = camera_.forward();
    fwd.y = 0.0f;
    fwd = glm::length(fwd) > 1e-4f ? glm::normalize(fwd) : glm::vec3(0.0f, 0.0f, -1.0f);
    const glm::vec3 eye = camera_.position();
    const float ahead = std::max(params_.ripples.aheadDistance, 4.0f);
    const glm::vec2 xz = glm::vec2(eye.x, eye.z) + glm::vec2(fwd.x, fwd.z) * ahead;
    const Params::Ripples& p = params_.ripples;
    // Slightly deeper than a live click so rings stay readable after a couple of seconds of damping.
    ripples_->addSplat(xz, p.mouseSplatRadius, -std::max(p.mouseSplatDepth, 0.04f));
}

// Regenerates the waves if their parameters changed and centers the fade on the current camera,
// then updates the flow field (its Stokes drift depends on the waves).
void App::updateWaves() {
    waves_.configure(params_.waves);
    const glm::vec3 cam = camera_.position();
    waves_.setOrigin(glm::vec2(cam.x, cam.z));
    flow_.configure(params_.flow, waves_);
}

void App::advanceSimulation(double frameDt) {
    stats_.substeps = 0;
    stats_.simMs = 0.0f;
    stats_.fireMs = 0.0f;
    stats_.smokeMs = 0.0f;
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
    const auto t = static_cast<float>(stats_.simTime);
    const float fdt = static_cast<float>(dt);
    lod_.step(fdt, params_.lod);
    lanterns_.step(params_, waves_, flow_, ripples_->heights(), t, fdt);
    fire_.step(particles_, lanterns_, lod_, params_, t, fdt);
    smoke_.step(particles_, lanterns_, lod_, flow_, params_, t, fdt);
    stats_.fireMs += fire_.stats().stepMs;
    stats_.smokeMs += smoke_.stats().stepMs;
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
    const int outW = stats_.framebufferW;
    const int outH = stats_.framebufferH;
    if (outW <= 0 || outH <= 0) return; // minimized

    int sceneW = outW;
    int sceneH = outH;
    render::sceneRenderSize(outW, outH, sceneW, sceneH);
    stats_.sceneW = sceneW;
    stats_.sceneH = sceneH;

    // Aspect from the output canvas so picks/orbit match the window; scene size keeps the same ratio.
    const Params::Camera& c = params_.camera;
    camera_.setPerspective(c.fovDeg, static_cast<float>(outW) / static_cast<float>(outH), c.nearZ, c.farZ);
    const glm::mat4 view = camera_.view();
    const glm::mat4 proj = camera_.projection();
    const render::RenderContext ctx{params_, waves_, flow_, lanterns_, particles_, *ripples_, view, proj, proj * view,
                                    camera_.position(), static_cast<float>(stats_.simTime), sceneW, sceneH, outW,
                                    outH};
    renderer_->render(ctx, lod_);

    const render::RenderStats& rs = renderer_->stats();
    stats_.reflectionGpuMs = rs.reflectionGpuMs;
    stats_.reflectionW = rs.reflectionWidth;
    stats_.reflectionH = rs.reflectionHeight;
    stats_.sceneGpuMs = rs.sceneGpuMs;
    stats_.postGpuMs = rs.postGpuMs;
    stats_.rippleGpuMs = ripples_->stats().gpuMs;
    stats_.drawCalls = rs.drawCalls;
    stats_.waterVertices = rs.waterVertices;
    stats_.waterTriangles = rs.waterTriangles;
    stats_.lanternInstances = rs.lanternInstances;
    stats_.flowArrows = rs.flowArrows;
    stats_.fireInstances = rs.fireInstances;
    stats_.smokeInstances = rs.smokeInstances;
    stats_.farGlowInstances = rs.farGlowInstances;
    stats_.particlePrepareMs = rs.particlePrepareMs;
    stats_.particlesAlive = particles_.alive();
    stats_.particleCapacity = particles_.capacity();
    stats_.lodNear = lod_.stats().nearCount;
    stats_.lodMid = lod_.stats().midCount;
    stats_.lodFar = lod_.stats().farCount;
}

void App::drawUi() {
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    if (uiTest_) uiTest_->beginFrame();
    ImGui::NewFrame();

    UiActions actions;
    // The scripted demo shows the panel alone whenever it shows the UI.
    const bool demo = !options_.demoPath.empty();
    ui_.setTopInset(platform::uiTopInset());
    if (showUi_ && !demo) ui_.drawToolbar(params_, stats_, shaderStatus_, panelOpen_, actions);
    if (showUi_ && (panelOpen_ || demo)) {
        const GLuint preview = params_.ripples.showTexture ? ripples_->renderPreview(params_.ripples) : 0;
        const UiInputs in{stats_,
                          camera_,
                          waves_,
                          flow_,
                          lanterns_.stats(),
                          fire_.stats(),
                          smoke_.stats(),
                          lod_.stats(),
                          ripples_->stats(),
                          rippleCheck_,
                          renderer_->waveCheckResult(),
                          renderer_->flowCheckResult(),
                          renderer_->lightStats(),
                          renderer_->reflectionTexture(),
                          preview,
                          shaderStatus_};
        ui_.draw(params_, in, actions);
    }
    if (uiTest_) uiTest_->endFrame(actions);

    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    handleUiActions(actions);
    handleUiActions(platform::takePageActions());
}

void App::handleUiActions(const UiActions& a) {
    if (a.togglePanel) panelOpen_ = !panelOpen_;
    if (a.reloadShaders) {
        shaders_->reloadAll();
        shaderStatus_ = shaders_->lastReport();
    }
    if (a.referenceCamera) applyReferenceCamera();
    if (a.resetOrbitCamera) applyOrbitCamera();
    if (a.highCamera) applyHighCamera();
    if (a.followLantern) applyFollowCamera();
    if (a.toggleCameraMode) {
        following_ = false;
        camera_.setMode(camera_.mode() == gfx::CameraMode::Orbit ? gfx::CameraMode::Fly : gfx::CameraMode::Orbit);
    }
    if (a.saveScreenshot) screenshotRequested_ = true;
    if (a.runWaveCheck) renderer_->requestWaveCheck();
    if (a.clearWaveCheck) renderer_->clearWaveCheck();
    if (a.runFlowCheck) renderer_->requestFlowCheck();
    if (a.runRippleCheck) rippleCheck_ = ripples_->checkShift(kRippleCheckShift);
    if (a.respawnLanterns) lanterns_.requestRespawnAll();
}

void App::onKey(GLFWwindow* window, int key, int /*scancode*/, int action, int /*mods*/) {
    if (action != GLFW_PRESS) return;
    App* app = static_cast<App*>(glfwGetWindowUserPointer(window));
    const bool uiTyping = app->imguiReady_ && ImGui::GetIO().WantCaptureKeyboard;

    UiActions a;
    switch (key) {
    case GLFW_KEY_ESCAPE: // a web page has nothing to quit to
        if constexpr (!gfx::kWebGL) glfwSetWindowShouldClose(window, GLFW_TRUE);
        break;
    case GLFW_KEY_F1: // also brings the toolbar back after --no-ui
        app->showUi_ = true;
        a.togglePanel = true;
        break;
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
    if (!app->imguiReady_ || !app->renderer_) return;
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
