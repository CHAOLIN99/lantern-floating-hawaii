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
        ImGui::Text("Sim: %d steps this frame, %.3f ms", stats.substeps, stats.simMs);
        ImGui::Text("Sim time: %.2f s  (%lld steps)", stats.simTime, stats.totalSteps);
        ImGui::Text("Framebuffer %dx%d  (window %dx%d)", stats.framebufferW, stats.framebufferH, stats.windowW,
                    stats.windowH);
    }

    if (ImGui::CollapsingHeader("Scene", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (resetButton("scene")) params.scene = Params::Scene{};
        ImGui::SliderFloat("Time scale", &params.scene.timeScale, 0.0f, 3.0f);
        ImGui::Checkbox("Paused (Space)", &params.scene.paused);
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

    if (ImGui::CollapsingHeader("Rendering", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (resetButton("rendering")) params.rendering = Params::Rendering{};
        ImGui::ColorEdit3("Clear color", glm::value_ptr(params.rendering.clearColor), ImGuiColorEditFlags_Float);
        ImGui::Checkbox("Show grid", &params.rendering.showGrid);
        ImGui::Checkbox("VSync", &params.rendering.vsync);
        if (ImGui::Button("Reload shaders (F5)")) actions.reloadShaders = true;
        ImGui::SameLine();
        if (ImGui::Button("Screenshot (F12)")) actions.saveScreenshot = true;
        if (!shaderStatus.empty()) ImGui::TextWrapped("%s", shaderStatus.c_str());
    }

    ImGui::End();
}
