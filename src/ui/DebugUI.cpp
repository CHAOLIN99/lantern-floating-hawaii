#include "ui/DebugUI.h"

#include "gfx/Camera.h"

#include <imgui.h>

#include <glm/gtc/type_ptr.hpp>

#include <algorithm>

namespace {

bool resetButton(const char* id) {
    ImGui::PushID(id);
    bool pressed = ImGui::SmallButton("Reset");
    ImGui::PopID();
    return pressed;
}

bool hdrColor(const char* label, glm::vec3& c) {
    return ImGui::ColorEdit3(label, glm::value_ptr(c), ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
}

void drawSky(Params::Sky& s) {
    if (resetButton("sky")) s = Params::Sky{};
    ImGui::SeparatorText("Gradient");
    hdrColor("Horizon", s.horizonColor);
    hdrColor("Mid", s.midColor);
    hdrColor("Top", s.topColor);
    ImGui::SliderFloat("Mid elevation", &s.midElevationDeg, 1.0f, 30.0f, "%.1f deg");
    ImGui::SliderFloat("Top elevation", &s.topElevationDeg, 5.0f, 90.0f, "%.1f deg");
    ImGui::SliderFloat("Anti-sun horizon", &s.antiSunHorizon, 0.0f, 1.0f);
    ImGui::SeparatorText("Sun");
    hdrColor("Sun color", s.sunColor);
    ImGui::SliderFloat("Disc intensity", &s.sunDiscIntensity, 0.0f, 200.0f, "%.1f", ImGuiSliderFlags_Logarithmic);
    ImGui::SliderFloat("Disc radius", &s.sunDiscRadiusDeg, 0.1f, 3.0f, "%.2f deg");
    ImGui::SliderFloat("Halo intensity", &s.haloIntensity, 0.0f, 10.0f);
    ImGui::SliderFloat("Halo power", &s.haloPower, 10.0f, 2000.0f, "%.0f", ImGuiSliderFlags_Logarithmic);
    ImGui::SliderFloat("Glow intensity", &s.glowIntensity, 0.0f, 5.0f);
    ImGui::SliderFloat("Glow power", &s.glowPower, 1.0f, 100.0f, "%.1f", ImGuiSliderFlags_Logarithmic);
    ImGui::SeparatorText("Clouds");
    ImGui::SliderFloat("Band low", &s.cloudLowDeg, 0.0f, 20.0f, "%.1f deg");
    ImGui::SliderFloat("Band high", &s.cloudHighDeg, 1.0f, 60.0f, "%.1f deg");
    ImGui::SliderFloat("Lower fade", &s.cloudLowFadeDeg, 0.1f, 10.0f, "%.1f deg");
    ImGui::SliderFloat("Upper fade", &s.cloudHighFadeDeg, 0.1f, 40.0f, "%.1f deg");
    ImGui::SliderFloat("Coverage", &s.cloudCoverage, 0.0f, 1.0f);
    ImGui::SliderFloat("Softness", &s.cloudSoftness, 0.01f, 1.0f);
    ImGui::SliderFloat("Scale", &s.cloudScale, 0.05f, 5.0f, "%.2f", ImGuiSliderFlags_Logarithmic);
    ImGui::SliderFloat("Curvature", &s.cloudCurvature, 0.01f, 0.5f);
    ImGui::SliderFloat("Drift speed", &s.cloudSpeed, 0.0f, 0.05f, "%.4f");
    hdrColor("Underside", s.cloudColor);
    ImGui::SliderFloat("Edge glow", &s.cloudEdgeGlow, 0.0f, 10.0f);
    ImGui::SliderFloat("Under glow", &s.cloudUnderGlow, 0.0f, 3.0f);
}

void drawShore(Params::Shore& s) {
    if (resetButton("shore")) s = Params::Shore{};
    ImGui::SeparatorText("Layout (rebuilds mesh)");
    int seed = static_cast<int>(s.seed);
    if (ImGui::InputInt("Seed", &seed)) s.seed = static_cast<unsigned>(std::max(seed, 0));
    ImGui::SliderFloat("Start azimuth", &s.startAzimuthDeg, -90.0f, 90.0f, "%.1f deg");
    ImGui::SliderFloat("End azimuth", &s.endAzimuthDeg, -90.0f, 120.0f, "%.1f deg");
    ImGui::SliderFloat("Start distance", &s.startDistance, 200.0f, 3000.0f, "%.0f m");
    ImGui::SliderFloat("End distance", &s.endDistance, 200.0f, 3000.0f, "%.0f m");
    ImGui::SliderFloat("Max height", &s.maxHeightDeg, 0.2f, 10.0f, "%.2f deg");
    ImGui::SliderInt("City lights", &s.lightCount, 0, 400);
    ImGui::SeparatorText("Look");
    hdrColor("Base color", s.baseColor);
    hdrColor("Crest color", s.crestColor);
    ImGui::SliderFloat("Haze", &s.haze, 0.0f, 1.0f);
    hdrColor("Light color", s.lightColor);
    ImGui::SliderFloat("Light intensity", &s.lightIntensity, 0.0f, 50.0f);
    ImGui::SliderFloat("Light size", &s.lightSizePx, 1.0f, 10.0f, "%.1f px");
    ImGui::SliderFloat("Flicker", &s.lightFlicker, 0.0f, 1.0f);
    ImGui::SliderFloat("Flicker speed", &s.lightFlickerSpeed, 0.0f, 10.0f);
}

} // namespace

void DebugUI::draw(Params& params, const FrameStats& stats, const gfx::Camera& camera,
                   const std::string& shaderStatus, UiActions& actions) {
    ImGui::SetNextWindowPos(ImVec2(10.0f, 10.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(380.0f, 0.0f), ImGuiCond_FirstUseEver);
    ImGui::Begin("Lanterns");

    if (ImGui::CollapsingHeader("Performance", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Text("FPS: %.1f  (%.2f ms)", stats.fps, stats.frameMs);
        float maxMs = *std::max_element(stats.frameMsHistory.begin(), stats.frameMsHistory.end());
        ImGui::PlotLines("##frametime", stats.frameMsHistory.data(), FrameStats::kHistory, stats.historyOffset,
                         "frame time (ms)", 0.0f, std::max(maxMs, 20.0f), ImVec2(-1.0f, 50.0f));
        ImGui::Text("GPU: scene %.3f ms, post %.3f ms", stats.sceneGpuMs, stats.postGpuMs);
        ImGui::Text("Draw calls: %d (+ ImGui)", stats.drawCalls);
        ImGui::Text("Sim: %d steps this frame, %.3f ms", stats.substeps, stats.simMs);
        ImGui::Text("Sim time: %.2f s  (%lld steps)", stats.simTime, stats.totalSteps);
        ImGui::Text("Framebuffer %dx%d  (window %dx%d)", stats.framebufferW, stats.framebufferH, stats.windowW,
                    stats.windowH);
    }

    if (ImGui::CollapsingHeader("Scene", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (resetButton("scene")) params.scene = Params::Scene{};
        ImGui::SliderFloat("Time scale", &params.scene.timeScale, 0.0f, 3.0f);
        ImGui::Checkbox("Paused (Space)", &params.scene.paused);
        ImGui::SliderFloat("Sun height", &params.scene.sunElevationDeg, -5.0f, 60.0f, "%.1f deg");
        ImGui::SliderFloat("Sun angle", &params.scene.sunAzimuthDeg, -180.0f, 180.0f, "%.1f deg");
    }

    if (ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (resetButton("camera")) params.camera = Params::Camera{};
        if (ImGui::Button("Reference shot (1)")) actions.referenceCamera = true;
        ImGui::SameLine();
        if (ImGui::Button("Orbit view")) actions.resetOrbitCamera = true;
        int mode = camera.mode() == gfx::CameraMode::Orbit ? 0 : 1;
        int newMode = mode;
        ImGui::RadioButton("Orbit", &newMode, 0);
        ImGui::SameLine();
        ImGui::RadioButton("Fly", &newMode, 1);
        if (newMode != mode) actions.toggleCameraMode = true;
        ImGui::SliderFloat("FOV", &params.camera.fovDeg, 20.0f, 100.0f, "%.0f deg");
        ImGui::SliderFloat("Fly speed", &params.camera.flySpeed, 0.5f, 200.0f, "%.1f m/s",
                           ImGuiSliderFlags_Logarithmic);
        ImGui::SliderFloat("Look sensitivity", &params.camera.lookSensitivity, 0.001f, 0.02f, "%.4f");
        glm::vec3 p = camera.position();
        ImGui::Text("Pos (%.2f, %.2f, %.2f)", p.x, p.y, p.z);
        ImGui::Text("Yaw %.1f  Pitch %.1f deg", glm::degrees(camera.yaw()), glm::degrees(camera.pitch()));
    }

    if (ImGui::CollapsingHeader("Sky")) drawSky(params.sky);
    if (ImGui::CollapsingHeader("Shoreline")) drawShore(params.shore);

    if (ImGui::CollapsingHeader("Rendering", ImGuiTreeNodeFlags_DefaultOpen)) {
        Params::Rendering& r = params.rendering;
        if (resetButton("rendering")) r = Params::Rendering{};
        ImGui::SliderFloat("Exposure", &r.exposure, 0.05f, 8.0f, "%.2f", ImGuiSliderFlags_Logarithmic);
        ImGui::SliderFloat("Bloom strength", &r.bloomStrength, 0.0f, 3.0f);
        ImGui::SliderFloat("Bloom threshold", &r.bloomThreshold, 0.0f, 5.0f);
        ImGui::SliderFloat("Bloom knee", &r.bloomKnee, 0.0f, 2.0f);
        ImGui::SliderFloat("Bloom radius", &r.bloomRadius, 0.5f, 3.0f);
        ImGui::SliderFloat("Vignette", &r.vignette, 0.0f, 1.0f);
        hdrColor("Deep water", r.waterDeepColor);
        ImGui::SliderFloat("Fresnel F0", &r.fresnelF0, 0.0f, 0.2f, "%.3f");
        ImGui::SliderFloat("Fog density", &r.fogDensity, 0.0f, 0.003f, "%.5f /m");
        ImGui::SliderFloat("Sun in reflection", &r.reflectionSunScale, 0.0f, 1.0f);
        ImGui::Checkbox("Show grid", &r.showGrid);
        ImGui::SameLine();
        ImGui::Checkbox("VSync", &r.vsync);
        if (ImGui::Button("Reload shaders (F5)")) actions.reloadShaders = true;
        ImGui::SameLine();
        if (ImGui::Button("Screenshot (F12)")) actions.saveScreenshot = true;
        if (!shaderStatus.empty()) ImGui::TextWrapped("%s", shaderStatus.c_str());
    }

    ImGui::End();
}
