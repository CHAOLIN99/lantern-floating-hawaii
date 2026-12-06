#include "ui/DebugUI.h"

#include "fx/FireEmitter.h"
#include "fx/LodManager.h"
#include "fx/SmokeEmitter.h"
#include "gfx/Camera.h"
#include "gfx/GLPlatform.h"
#include "render/FlowDebug.h"
#include "render/LightManager.h"
#include "render/WaveCheck.h"
#include "sim/Flicker.h"
#include "sim/FlowField.h"
#include "sim/LanternSim.h"
#include "sim/RippleSim.h"
#include "sim/WaveModel.h"

#include <imgui.h>

#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>
#include <cfloat>
#include <cstdarg>
#include <cstdio>
#include <type_traits>

namespace {

// Panel palette: slate surfaces with the lantern-paper amber as the single accent.
const ImVec4 kAccent(1.00f, 0.69f, 0.33f, 1.00f);
const ImVec4 kGood(0.45f, 0.86f, 0.55f, 1.00f);
const ImVec4 kWarn(1.00f, 0.72f, 0.30f, 1.00f);
const ImVec4 kBad(1.00f, 0.42f, 0.42f, 1.00f);

ImVec4 withAlpha(ImVec4 c, float a) {
    c.w = a;
    return c;
}

bool resetButton(const char* id) {
    ImGui::PushID(id);
    bool pressed = ImGui::SmallButton("Reset");
    ImGui::PopID();
    return pressed;
}

bool hdrColor(const char* label, glm::vec3& c) {
    return ImGui::ColorEdit3(label, glm::value_ptr(c), ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
}

void tooltip(const char* text) {
    ImGui::SetItemTooltip("%s", text);
}

// One label / value row of a two-column readout table.
void statRow(const char* label, const char* fmt, ...) IM_FMTARGS(2);
void statRow(const char* label, const char* fmt, ...) {
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TextDisabled("%s", label);
    ImGui::TableNextColumn();
    va_list args;
    va_start(args, fmt);
    ImGui::TextV(fmt, args);
    va_end(args);
}

bool beginStatTable(const char* id) {
    if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_PadOuterX)) return false;
    ImGui::TableSetupColumn("label", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 7.0f);
    ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
    return true;
}

// Collapsing header with a quiet "Reset" button on its right edge, usable while collapsed.
// --demo can force one section open (and the others closed) so the swept slider stays visible.
bool section(const char* label, bool defaultOpen, int focusId, int demoFocus, bool* reset) {
    if (demoFocus != 0) ImGui::SetNextItemOpen(demoFocus == focusId, ImGuiCond_Always);
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_AllowOverlap;
    if (demoFocus == 0 && defaultOpen) flags |= ImGuiTreeNodeFlags_DefaultOpen;
    const bool open = ImGui::CollapsingHeader(label, flags);
    if (reset != nullptr) {
        const ImVec2 min = ImGui::GetItemRectMin();
        const ImVec2 max = ImGui::GetItemRectMax();
        const ImGuiStyle& style = ImGui::GetStyle();
        const float w = ImGui::CalcTextSize("Reset").x + style.FramePadding.x * 2.0f;
        ImGui::SameLine();
        ImGui::SetCursorScreenPos(ImVec2(max.x - w - style.FramePadding.x,
                                         min.y + (max.y - min.y - ImGui::GetTextLineHeight()) * 0.5f -
                                             style.FramePadding.y));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        if (resetButton(label)) *reset = true;
        ImGui::PopStyleColor(2);
        tooltip("Restore this section's defaults");
    }
    return open;
}

// A button that shows an on/off state: filled with the accent color while on.
bool toggleButton(const char* label, bool on) {
    if (on) {
        ImGui::PushStyleColor(ImGuiCol_Button, withAlpha(kAccent, 0.55f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, withAlpha(kAccent, 0.70f));
    }
    const bool pressed = ImGui::Button(label);
    if (on) ImGui::PopStyleColor(2);
    return pressed;
}

// A toolbar toggle bound to one Params switch.
void viewToggle(const char* label, bool& value, const char* help) {
    ImGui::SameLine();
    if (toggleButton(label, value)) value = !value;
    tooltip(help);
}
void drawSky(Params::Sky& s) {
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

void drawWaves(Params::Waves& w, const sim::WaveModel& model, const render::WaveCheckResult& check,
               UiActions& actions) {
    ImGui::SliderFloat("Amplitude scale", &w.amplitudeScale, 0.0f, 3.0f);
    ImGui::SliderFloat("Wavelength scale", &w.wavelengthScale, 0.25f, 3.0f);
    ImGui::SliderFloat("Wind direction", &w.windDirDeg, -180.0f, 180.0f, "%.0f deg");
    ImGui::SliderFloat("Direction spread", &w.spreadDeg, 0.0f, 90.0f, "%.0f deg");
    ImGui::SliderFloat("Steepness Q", &w.steepness, 0.0f, 1.0f);
    ImGui::SliderInt("Wave count", &w.count, 1, sim::WaveModel::kMaxWaves);
    int seed = static_cast<int>(w.seed);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7.0f);
    if (ImGui::InputInt("Seed", &seed)) w.seed = static_cast<unsigned>(std::max(seed, 0));
    ImGui::SameLine();
    if (ImGui::Button("Randomize")) ++w.seed;
    ImGui::Text("sum(Q k A) = %.3f%s", model.steepnessSum(),
                model.steepnessClamped() ? "  (Q clamped to keep <= 0.6)" : "");

    if (ImGui::TreeNode("JONSWAP spectrum and fade")) {
        ImGui::SliderFloat("Wind speed U10", &w.windSpeed, 2.0f, 20.0f, "%.1f m/s");
        ImGui::SliderFloat("JONSWAP gamma", &w.jonswapGamma, 1.0f, 7.0f);
        ImGui::SliderFloat("Spectrum scale", &w.spectrumScale, 0.0f, 3.0f);
        ImGui::SliderFloat("Min wavelength", &w.minWavelength, 0.1f, 5.0f, "%.2f m");
        ImGui::SliderFloat("Max wavelength", &w.maxWavelength, 1.0f, 60.0f, "%.1f m");
        ImGui::SliderFloat("Min amplitude", &w.minAmplitude, 0.0f, 0.1f, "%.3f m");
        ImGui::SliderFloat("Max amplitude", &w.maxAmplitude, 0.0f, 0.5f, "%.3f m");
        ImGui::SliderFloat("Wavelength jitter", &w.wavelengthJitter, 0.0f, 0.4f);
        ImGui::SliderFloat("Fade start", &w.fadeStartWavelengths, 2.0f, 60.0f, "%.0f wavelengths");
        ImGui::SliderFloat("Fade end", &w.fadeEndWavelengths, 3.0f, 120.0f, "%.0f wavelengths");
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("Detail normals")) {
        ImGui::Checkbox("Enabled", &w.detailNormals);
        ImGui::SliderFloat("Strength", &w.detailStrength, 0.0f, 1.5f);
        ImGui::SliderFloat("Variance to sigma2", &w.detailVariance, 0.0f, 2.0f);
        ImGui::SliderFloat("Fade start", &w.detailFadeStart, 5.0f, 120.0f, "%.0f m");
        ImGui::SliderFloat("Fade end", &w.detailFadeEnd, 20.0f, 400.0f, "%.0f m");
        ImGui::SliderFloat("Scale 0", &w.detailScale0, 0.05f, 2.0f, "%.3f /m");
        ImGui::SliderFloat("Scale 1", &w.detailScale1, 0.0f, 4.0f, "%.3f /m");
        ImGui::SliderFloat("Scale 2", &w.detailScale2, 0.0f, 8.0f, "%.3f /m");
        ImGui::SliderFloat("Angle 0", &w.detailAngle0Deg, -180.0f, 180.0f, "%.0f deg");
        ImGui::SliderFloat("Angle 1", &w.detailAngle1Deg, -180.0f, 180.0f, "%.0f deg");
        ImGui::SliderFloat("Angle 2", &w.detailAngle2Deg, -180.0f, 180.0f, "%.0f deg");
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("Wave list")) {
        if (ImGui::BeginTable("waves", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchSame)) {
            ImGui::TableSetupColumn("lambda (m)");
            ImGui::TableSetupColumn("A (m)");
            ImGui::TableSetupColumn("dir (deg)");
            ImGui::TableSetupColumn("speed (m/s)");
            ImGui::TableHeadersRow();
            for (const sim::GerstnerWave& g : model.waves()) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::Text("%.2f", g.wavelength);
                ImGui::TableNextColumn();
                ImGui::Text("%.3f", g.amplitude);
                ImGui::TableNextColumn();
                ImGui::Text("%.0f", glm::degrees(std::atan2(g.dir.x, -g.dir.y)));
                ImGui::TableNextColumn();
                ImGui::Text("%.2f", g.omega / g.k);
            }
            ImGui::EndTable();
        }
        ImGui::TreePop();
    }

    ImGui::SeparatorText("CPU vs GPU check");
    if (ImGui::Button("Check 100 points")) actions.runWaveCheck = true;
    ImGui::SameLine();
    if (ImGui::Button("Clear")) actions.clearWaveCheck = true;
    ImGui::SameLine();
    ImGui::Checkbox("Markers", &w.showMarkers);
    if (check.valid) {
        const ImVec4 color = check.passed() ? kGood : kBad;
        ImGui::TextColored(color, "%s (tolerance %.0f cm) at t = %.2f s", check.passed() ? "PASS" : "FAIL",
                           render::WaveCheckResult::kTolerance * 100.0f, check.time);
        ImGui::Text("CPU vs GLSL height: max %.2e m (%d points)", check.maxGpuError, check.points);
        ImGui::Text("Marker vs rendered mesh: max %.2f mm, mean %.2f mm", check.maxMeshError * 1000.0f,
                    check.meanMeshError * 1000.0f);
        ImGui::Text("  %d of %d points covered by the mesh", check.meshPoints, check.points);
        ImGui::Text("Search residual: max %.2e m", check.maxResidual);
    } else {
        ImGui::TextDisabled("Not run yet");
    }
}

void drawSpacing(const sim::LanternStats& s) {
    using Stats = sim::LanternStats;
    ImGui::SeparatorText("Lantern spacing (clumping check)");
    if (!s.spacingValid) {
        ImGui::TextDisabled("Not measured yet");
        return;
    }
    const float ratio = s.nnStart > 0.0f ? s.nnMean / s.nnStart : 1.0f;
    const float nearRatio = s.nnStartNear > 0.0f ? s.nnMeanNear / s.nnStartNear : 1.0f;
    const float worst = std::max(std::fabs(s.nnRatioMin - 1.0f), std::fabs(s.nnRatioMax - 1.0f));
    const ImVec4 color = worst <= 0.2f ? kGood : kBad;
    ImGui::Text("Mean nearest-neighbour distance: %.2f m", s.nnMean);
    ImGui::TextColored(color, "  start %.2f m (t = %.1f s), now x%.3f, range x%.3f .. x%.3f", s.nnStart,
                       s.nnStartTime, ratio, s.nnRatioMin, s.nnRatioMax);
    ImGui::Text("Within %.0f m ahead: %.2f m (start %.2f), now x%.3f, range x%.3f .. x%.3f", Stats::kBandEdges[1],
                s.nnMeanNear, s.nnStartNear, nearRatio, s.nnNearRatioMin, s.nnNearRatioMax);
    const int n = std::min(s.spacingHistoryCount, Stats::kSpacingHistory);
    if (n > 1) {
        const int offset = s.spacingHistoryCount > Stats::kSpacingHistory ? s.spacingHistoryOffset : 0;
        ImGui::PlotLines("##spacing", s.spacingHistory, n, offset, "all-lantern ratio, 1 s/sample (0.8 .. 1.2)",
                         0.8f, 1.2f, ImVec2(-1.0f, 50.0f));
    }
}

void drawFlow(Params::Flow& f, const sim::FlowField& flow, const sim::LanternStats& lanterns,
              const render::FlowCheckResult& check, UiActions& actions) {
    ImGui::SliderFloat("Drift speed", &f.driftSpeed, 0.0f, 1.0f, "%.3f m/s");
    ImGui::SliderFloat("Drift direction", &f.driftDirDeg, -180.0f, 180.0f, "%.0f deg");
    ImGui::SliderFloat("Curl strength", &f.curlStrength, 0.0f, 1.0f, "%.3f m/s rms");
    ImGui::SliderFloat("Curl frequency", &f.curlFrequency, 0.005f, 0.5f, "%.3f 1/m", ImGuiSliderFlags_Logarithmic);
    ImGui::SliderFloat("Curl time scale", &f.curlTimeScale, 0.0f, 0.5f, "%.3f");
    int seed = static_cast<int>(f.curlSeed);
    if (ImGui::InputInt("Curl seed", &seed)) f.curlSeed = static_cast<unsigned>(std::max(seed, 0));
    ImGui::SliderFloat("Stokes multiplier", &f.stokesMultiplier, 0.0f, 5.0f);
    const glm::vec2 st = flow.stokes();
    const glm::vec2 u = flow.uniformVelocity();
    ImGui::Text("Stokes drift %.4f m/s (%.0f deg); uniform current %.4f m/s", glm::length(st),
                glm::degrees(std::atan2(st.x, -st.y)), glm::length(u));
    ImGui::Text("Lanterns: |v - uniform| rms %.3f m/s; yaw rate mean %.2f, max %.2f deg/s", lanterns.swirlRms,
                lanterns.meanYawRateDeg, lanterns.maxYawRateDeg);

    ImGui::Checkbox("Show flow arrows", &f.showArrows);
    ImGui::SameLine();
    ImGui::Checkbox("Show lantern trails", &f.showTrails);
    if (ImGui::TreeNode("Arrow grid")) {
        ImGui::SliderFloat("Spacing", &f.arrowSpacing, 0.5f, 10.0f, "%.1f m");
        ImGui::SliderFloat("Extent", &f.arrowExtent, 5.0f, 200.0f, "%.0f m");
        ImGui::SliderFloat("Length", &f.arrowSeconds, 0.5f, 30.0f, "%.1f s x speed");
        ImGui::SliderFloat("Fade distance", &f.arrowFadeDistance, 10.0f, 400.0f, "%.0f m");
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("Trails")) {
        ImGui::SliderFloat("Trail length", &f.trailSeconds, 2.0f, 120.0f, "%.0f s");
        ImGui::SliderFloat("Point interval", &f.trailInterval, 0.1f, 2.0f, "%.2f s");
        ImGui::TreePop();
    }

    drawSpacing(lanterns);

    ImGui::SeparatorText("CPU vs GPU check");
    if (ImGui::Button("Check flow")) actions.runFlowCheck = true;
    if (check.valid) {
        const ImVec4 color = check.passed() ? kGood : kBad;
        ImGui::SameLine();
        ImGui::TextColored(color, "%s at t = %.2f s: max error %.2e m/s over %d points", check.passed() ? "PASS" : "FAIL",
                           check.time, check.maxError, check.points);
    }
}

void drawLanternPhysics(Params::LanternPhysics& p, Params::Lanterns& l, const sim::LanternStats& s) {
    ImGui::SeparatorText("Buoyancy and tilt");
    ImGui::SliderFloat("Buoyancy k", &p.buoyancyK, 1.0f, 200.0f, "%.1f 1/s^2", ImGuiSliderFlags_Logarithmic);
    ImGui::SliderFloat("Damping ratio", &p.buoyancyDamping, 0.05f, 2.0f);
    ImGui::SliderFloat("Draft", &p.draft, 0.0f, 1.0f, "%.2f of float");
    ImGui::SliderFloat("Tilt k", &p.tiltK, 1.0f, 200.0f, "%.1f 1/s^2", ImGuiSliderFlags_Logarithmic);
    ImGui::SliderFloat("Tilt damping", &p.tiltDamping, 0.05f, 2.0f);
    ImGui::SliderFloat("Tilt limit", &p.tiltLimitDeg, 0.0f, 45.0f, "%.1f deg");
    ImGui::SliderFloat("Tilt ref size", &p.tiltRefSize, 0.05f, 1.0f, "%.2f m");
    ImGui::SeparatorText("Drift");
    ImGui::SliderFloat("Drag", &p.drag, 0.05f, 10.0f, "%.2f 1/s", ImGuiSliderFlags_Logarithmic);
    ImGui::SliderFloat("Wander speed", &p.wanderSpeed, 0.0f, 0.3f, "%.3f m/s");
    ImGui::SliderFloat("Wander frequency", &p.wanderFrequency, 0.001f, 0.5f, "%.3f Hz", ImGuiSliderFlags_Logarithmic);
    ImGui::SliderFloat("Yaw spin", &p.yawSpin, 0.0f, 3.0f, "%.2f x vorticity");
    ImGui::SliderFloat("Yaw damping", &p.yawDamping, 0.01f, 10.0f, "%.2f 1/s", ImGuiSliderFlags_Logarithmic);
    ImGui::SeparatorText("Collisions");
    ImGui::Checkbox("Collisions", &p.collisions);
    ImGui::SameLine();
    ImGui::Checkbox("Show circles", &p.showCollisionCircles);
    ImGui::SliderInt("Iterations", &p.collisionIterations, 1, 8);
    ImGui::SliderFloat("Radius", &p.collisionRadius, 0.3f, 1.5f, "%.2f x size");
    ImGui::SliderFloat("Restitution", &p.restitution, 0.0f, 1.0f);

    if (ImGui::TreeNode("Spawning and recycling")) {
        if (resetButton("lanterns")) {
            const int count = l.count;
            const unsigned seed = l.seed;
            l = Params::Lanterns{};
            l.count = count;
            l.seed = seed;
        }
        ImGui::SliderFloat("Min size", &l.minSize, 0.1f, 1.0f, "%.2f m");
        ImGui::SliderFloat("Max size", &l.maxSize, 0.1f, 1.0f, "%.2f m");
        ImGui::SliderFloat("Far size scale", &l.farSizeScale, 0.3f, 1.0f);
        ImGui::SliderFloat("Strip length", &l.stripLength, 50.0f, 1000.0f, "%.0f m");
        ImGui::SliderFloat("Strip width", &l.stripWidth, 20.0f, 400.0f, "%.0f m");
        ImGui::SliderFloat("Strip back", &l.stripBack, 0.0f, 50.0f, "%.0f m");
        ImGui::SliderFloat("Spawn near", &l.spawnNear, 0.5f, 30.0f, "%.1f m");
        ImGui::SliderFloat("Spawn falloff", &l.spawnFalloff, 0.0f, 2.0f);
        ImGui::SliderFloat("Entry depth", &l.entryDepth, 0.0f, 10.0f, "%.1f m");
        ImGui::SliderFloat("Wedge half-width", &l.spawnWedgeHalfWidth, 0.0f, 30.0f, "%.1f m");
        ImGui::SliderFloat("Wedge slope", &l.spawnWedgeSlope, 0.0f, 3.0f);
        ImGui::SliderFloat("Min life", &l.minLife, 1.0f, 120.0f, "%.0f s");
        ImGui::SliderFloat("Mean life", &l.meanLife, 5.0f, 1200.0f, "%.0f s", ImGuiSliderFlags_Logarithmic);
        ImGui::SliderFloat("Fade time", &l.fadeTime, 0.05f, 5.0f, "%.2f s");
        ImGui::TreePop();
    }

    ImGui::SeparatorText("Readout");
    ImGui::Text("%d lanterns: %d fading in, %d recycling; %lld respawned", s.count, s.fadingIn, s.recycling,
                s.respawns);
    const ImVec4 color = s.overlapPairs == 0 ? kGood : kBad;
    ImGui::TextColored(color, "Overlapping pairs: %d (deepest %.1f mm)", s.overlapPairs, s.maxOverlap * 1000.0f);
    ImGui::Text("Worst since respawn: %.1f mm, in %lld steps", s.maxOverlapEver * 1000.0f, s.overlapStepsEver);
    ImGui::Text("Contact pair-steps resolved since respawn: %lld", s.contactsEver);
    ImGui::Text("By distance: <20 m %d, 20-80 m %d, >80 m %d", s.bands[0], s.bands[1], s.bands[2]);
    ImGui::Text("Mean drift along current: %.3f m/s", s.meanDriftAlong);
    ImGui::Text("Tilt: mean %.1f, max %.1f deg", s.meanTiltDeg, s.maxTiltDeg);
    ImGui::Text("Vertical speed rms %.3f m/s, |y - target| %.1f mm", s.rmsVelY, s.meanSurfaceGap * 1000.0f);
}

void drawLanternLook(Params::LanternLook& l) {
    ImGui::SeparatorText("Paper");
    hdrColor("Cream tint", l.paperCream);
    hdrColor("Orange tint", l.paperOrange);
    hdrColor("Candle color", l.candleColor);
    ImGui::SliderFloat("Glow", &l.glow, 0.0f, 30.0f, "%.2f", ImGuiSliderFlags_Logarithmic);
    ImGui::SliderFloat("Glow radius", &l.glowRadius, 0.1f, 2.0f, "%.2f x size");
    ImGui::SliderFloat("Glow variation", &l.glowVariation, 0.0f, 0.5f);
    ImGui::SliderFloat("Paper alpha", &l.paperAlpha, 0.0f, 1.0f);
    ImGui::SliderFloat("Paper alpha near flame", &l.paperAlphaNearFlame, 0.0f, 1.0f);
    ImGui::SliderFloat("Flame window", &l.flameWindow, 0.05f, 1.0f, "%.2f x size");
    ImGui::SliderFloat("Flame spot boost", &l.flameSpotBoost, 0.0f, 6.0f);
    ImGui::SliderFloat("Flame bloom", &l.flameBloom, 0.0f, 3.0f);
    ImGui::SliderFloat("Paper albedo", &l.paperAlbedo, 0.0f, 1.0f);
    ImGui::SliderFloat("Fibre", &l.fibre, 0.0f, 1.0f);
    ImGui::SeparatorText("Wood and light");
    hdrColor("Float color", l.floatColor);
    ImGui::SliderFloat("Wood grain", &l.woodGrain, 0.0f, 1.0f);
    ImGui::SliderFloat("Wet darkening", &l.wetDarkening, 0.0f, 1.0f);
    hdrColor("Frame color", l.frameColor);
    hdrColor("Cord color", l.cordColor);
    hdrColor("Blossom color", l.blossomColor);
    hdrColor("Leaf color", l.leafColor);
    hdrColor("Candle wax", l.candleWaxColor);
    ImGui::SliderFloat("Ambient", &l.ambient, 0.0f, 3.0f);
    ImGui::SliderFloat("Sun diffuse", &l.sunDiffuse, 0.0f, 3.0f);
    ImGui::SliderFloat("Candle on wood", &l.candleOnWood, 0.0f, 3.0f);
}

void drawLod(Params::Lod& lod, const FrameStats& stats, const fx::LodStats& s) {
    ImGui::SliderInt("Near count", &lod.nearCount, 0, 200);
    ImGui::SliderInt("Mid count", &lod.midCount, 0, 300);
    ImGui::SliderFloat("Blend time", &lod.blendTime, 0.05f, 2.0f, "%.2f s");
    ImGui::SliderFloat("Mid spawn rate", &lod.midSpawnRate, 0.0f, 60.0f, "%.0f /s x flicker");
    ImGui::SliderFloat("Mid sprite scale", &lod.midSpriteScale, 1.0f, 3.0f, "%.2f x");
    ImGui::SeparatorText("Far glow billboard");
    ImGui::SliderFloat("Size", &lod.farGlowSize, 0.05f, 1.0f, "%.2f x lantern");
    ImGui::SliderFloat("Intensity", &lod.farGlowIntensity, 0.0f, 8.0f);
    hdrColor("Color", lod.farGlowColor);
    ImGui::SeparatorText("Readout");
    ImGui::Text("Active: near %d, mid %d, far %d (targets %d / %d / %d)", s.nearCount, s.midCount, s.farCount,
                s.targetNear, s.targetMid, s.targetFar);
    ImGui::Text("Sprites: fire %d, smoke %d, far glow %d", stats.fireInstances, stats.smokeInstances,
                stats.farGlowInstances);
}

void drawFire(Params::Fire& f, const FrameStats& stats, const fx::FireStats& fire) {
    ImGui::Checkbox("Enabled", &f.enabled);
    ImGui::SliderFloat("Flame size", &f.flameSize, 0.25f, 2.0f);
    ImGui::SliderFloat("Spawn rate", &f.spawnRate, 0.0f, 200.0f, "%.0f /s x flicker (near)");
    ImGui::SliderFloat("Life min", &f.lifeMin, 0.05f, 2.0f, "%.2f s");
    ImGui::SliderFloat("Life max", &f.lifeMax, 0.05f, 2.0f, "%.2f s");
    ImGui::SliderFloat("Turbulence", &f.turbulence, 0.0f, 5.0f, "%.2f sizes/s^2");
    ImGui::SliderFloat("Buoyancy", &f.buoyancy, 0.0f, 6.0f, "%.2f sizes/s^2");
    ImGui::SliderFloat("Halo size", &f.haloSize, 0.0f, 1.5f, "%.2f x size");
    ImGui::SliderFloat("Halo intensity", &f.haloIntensity, 0.0f, 3.0f);
    ImGui::SliderInt("Particle cap", &f.capacity, 1000, 100000);
    if (ImGui::TreeNode("Motion")) {
        ImGui::SliderFloat("Rise speed min", &f.upSpeedMin, 0.0f, 2.0f, "%.2f sizes/s");
        ImGui::SliderFloat("Rise speed max", &f.upSpeedMax, 0.0f, 2.0f, "%.2f sizes/s");
        ImGui::SliderFloat("Side speed", &f.sideSpeed, 0.0f, 0.5f, "%.3f sizes/s");
        ImGui::SliderFloat("Wick radius", &f.wickRadius, 0.0f, 0.1f, "%.3f sizes");
        ImGui::SliderFloat("Turbulence frequency", &f.turbulenceFrequency, 0.5f, 40.0f, "%.1f /size");
        ImGui::SliderFloat("Turbulence speed", &f.turbulenceSpeed, 0.0f, 20.0f, "%.1f cells/s");
        ImGui::SliderFloat("Center pull", &f.centerPull, 0.0f, 200.0f, "%.0f 1/s^2");
        ImGui::SliderFloat("Side drag", &f.sideDrag, 0.0f, 20.0f, "%.1f 1/s");
        ImGui::SliderFloat("Sprite size", &f.spriteSize, 0.01f, 0.35f, "%.3f sizes");
        ImGui::SliderFloat("Growth", &f.growth, 1.0f, 3.0f, "%.2f x at mid-life");
        ImGui::SliderFloat("Top fraction", &f.topFraction, 0.3f, 1.0f, "%.2f of inner height");
        ImGui::SliderFloat("Top age rate", &f.topAgeRate, 1.0f, 10.0f);
        ImGui::SliderFloat("Containment core", &f.containmentCore, 0.0f, 0.5f, "%.2f x diameter");
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("Color over life")) {
        hdrColor("Life 0", f.color0);
        hdrColor("Stop 1", f.color1);
        hdrColor("Stop 2", f.color2);
        hdrColor("Life 1", f.color3);
        ImGui::SliderFloat("Stop 1 at", &f.stop1, 0.01f, 0.98f, "%.2f of life");
        ImGui::SliderFloat("Stop 2 at", &f.stop2, 0.02f, 0.99f, "%.2f of life");
        ImGui::SliderFloat("Intensity", &f.intensity, 0.0f, 8.0f, "%.3f", ImGuiSliderFlags_Logarithmic);
        ImGui::SliderFloat("Stretch", &f.stretch, 1.0f, 3.0f, "%.2f x tall");
        ImGui::SliderFloat("Soft distance", &f.softDistance, 0.0f, 0.2f, "%.3f m");
        ImGui::SliderFloat("Min sprite size", &f.minPixels, 0.0f, 4.0f, "%.1f px @720p");
        ImGui::TreePop();
    }
    f.lifeMax = std::max(f.lifeMax, f.lifeMin);
    f.upSpeedMax = std::max(f.upSpeedMax, f.upSpeedMin);
    f.stop2 = std::max(f.stop2, f.stop1 + 0.01f);

    ImGui::SeparatorText("Readout");
    ImGui::Text("Pool: %d alive / %d; fire sprites %d", stats.particlesAlive, stats.particleCapacity,
                stats.fireInstances);
    ImGui::Text("%d lanterns burning; fire sim %.3f ms/frame, upload %.3f ms", fire.burning, stats.fireMs,
                stats.particlePrepareMs);
    const bool inside = fire.maxReachSide <= 1.0f && fire.maxReachTop <= 1.0f;
    ImGui::TextColored(inside ? kGood : kBad,
                       "Sprite reach: %.2f of inner half-width, %.2f of paper top", fire.maxReachSide,
                       fire.maxReachTop);
}

void drawSmoke(Params::Smoke& s, const FrameStats& stats, const fx::SmokeStats& smoke) {
    ImGui::Checkbox("Enabled", &s.enabled);
    ImGui::SliderFloat("Spawn rate", &s.spawnRate, 0.0f, 20.0f, "%.1f /s x (1.3-f)");
    ImGui::SliderFloat("Life min", &s.lifeMin, 0.5f, 8.0f, "%.2f s");
    ImGui::SliderFloat("Life max", &s.lifeMax, 0.5f, 8.0f, "%.2f s");
    ImGui::SliderFloat("Rise speed", &s.riseSpeed, 0.0f, 1.0f, "%.2f m/s");
    ImGui::SliderFloat("Drag", &s.drag, 0.0f, 5.0f, "%.2f 1/s");
    ImGui::SliderFloat("Wind strength", &s.windStrength, 0.0f, 3.0f);
    ImGui::SliderFloat("Turbulence", &s.turbulence, 0.0f, 2.0f, "%.2f m/s^2");
    ImGui::SliderFloat("Size at birth", &s.size0, 0.01f, 0.3f, "%.3f m");
    ImGui::SliderFloat("Size at end", &s.size1, 0.05f, 1.0f, "%.3f m");
    ImGui::SliderFloat("Max alpha", &s.maxAlpha, 0.0f, 0.4f, "%.3f");
    hdrColor("Color", s.color);
    if (ImGui::TreeNode("Motion detail")) {
        ImGui::SliderFloat("Turbulence frequency", &s.turbulenceFrequency, 0.05f, 2.0f, "%.2f /m");
        ImGui::SliderFloat("Turbulence speed", &s.turbulenceSpeed, 0.0f, 1.0f, "%.2f cells/s");
        ImGui::SliderFloat("Stretch", &s.stretch, 1.0f, 2.0f);
        ImGui::SliderFloat("Soft distance", &s.softDistance, 0.0f, 0.3f, "%.3f m");
        ImGui::SliderFloat("Min sprite size", &s.minPixels, 0.0f, 4.0f, "%.1f px @720p");
        ImGui::TreePop();
    }
    s.lifeMax = std::max(s.lifeMax, s.lifeMin);
    s.size1 = std::max(s.size1, s.size0);
    ImGui::SeparatorText("Readout");
    ImGui::Text("%d smoke alive, %d sprites, %d lanterns emitting; sim %.3f ms/frame", smoke.alive,
                stats.smokeInstances, smoke.emitting, stats.smokeMs);
}

void drawFlicker(Params::Flicker& f, const sim::LanternStats& s, const fx::FireStats& fire) {
    ImGui::SliderFloat("Base", &f.base, sim::Flicker::kMin, sim::Flicker::kMax);
    ImGui::SliderFloat("Amplitude", &f.amplitude, 0.0f, 3.0f);
    ImGui::SliderFloat("Speed", &f.speed, 0.0f, 5.0f);
    ImGui::SliderFloat("Gust interval min", &f.gustIntervalMin, 0.5f, 60.0f, "%.1f s");
    ImGui::SliderFloat("Gust interval max", &f.gustIntervalMax, 0.5f, 120.0f, "%.1f s");
    ImGui::SliderFloat("Gust duration", &f.gustDuration, 0.05f, 2.0f, "%.2f s");
    ImGui::SliderFloat("Gust depth", &f.gustDepth, 0.0f, 0.6f);
    ImGui::SliderFloat("Glow smoothing", &f.glowSmoothing, 0.0f, 0.5f, "%.3f s");
    f.gustIntervalMax = std::max(f.gustIntervalMax, f.gustIntervalMin);
    ImGui::Text("f now: mean %.3f, range %.3f .. %.3f; %d in a gust, %lld gusts so far", s.flickerMean,
                s.flickerMin, s.flickerMax, s.gustsActive, s.gustsEver);
    const int n = std::min(fire.historyCount, fx::FireStats::kHistory);
    if (n > 1) {
        const int offset = fire.historyCount > fx::FireStats::kHistory ? fire.historyOffset : 0;
        ImGui::PlotLines("##flicker", fire.flickerHistory, n, offset, "nearest lantern, 2 s", sim::Flicker::kMin, sim::Flicker::kMax,
                         ImVec2(-1.0f, 50.0f));
    }
}

void drawReflection(Params::Reflection& r, const FrameStats& stats, unsigned texture) {
    ImGui::Checkbox("Enabled", &r.enabled);
    ImGui::SameLine();
    ImGui::Checkbox("Show texture", &r.showTexture);
    ImGui::SliderFloat("Resolution", &r.resolutionScale, 0.1f, 1.0f, "%.2f x framebuffer");
    ImGui::SliderFloat("Clip offset", &r.clipOffset, 0.0f, 1.0f, "%.2f m below y = 0");
    ImGui::SliderFloat("Distortion across", &r.distortH, 0.0f, 0.3f, "%.3f");
    ImGui::SliderFloat("Distortion vertical", &r.distortV, 0.0f, 0.4f, "%.3f");
    ImGui::SliderFloat("Blur across", &r.blurH, 0.0f, 8.0f, "%.1f texels");
    ImGui::SliderFloat("Blur vertical", &r.blurV, 0.0f, 8.0f, "%.1f texels");
    ImGui::SliderFloat("Strength", &r.strength, 0.0f, 8.0f);
    ImGui::SliderFloat("Min Fresnel", &r.minFresnel, 0.0f, 1.0f, "%.2f (reflected objects)");
    if (gfx::gpuTimersAvailable())
        ImGui::Text("Target %dx%d, GPU %.3f ms", stats.reflectionW, stats.reflectionH, stats.reflectionGpuMs);
    else
        ImGui::Text("Target %dx%d, GPU n/a", stats.reflectionW, stats.reflectionH);
    if (r.enabled && r.showTexture && texture != 0 && stats.reflectionW > 0) {
        const float w = ImGui::GetContentRegionAvail().x;
        const float h = w * static_cast<float>(stats.reflectionH) / static_cast<float>(stats.reflectionW);
        // The mirrored camera's image is upside down relative to the scene; flip it back for viewing.
        ImGui::Image(static_cast<ImTextureID>(texture), ImVec2(w, h), ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f));
    }
}

void drawRipples(Params::Ripples& r, const sim::RippleStats& s, const sim::RippleShiftCheck& check,
                 unsigned preview, UiActions& actions) {
    ImGui::Checkbox("Enabled", &r.enabled);
    ImGui::SameLine();
    ImGui::Checkbox("Feed lanterns", &r.feedLanterns);
    ImGui::SameLine();
    ImGui::Checkbox("Show texture", &r.showTexture);
    ImGui::SliderFloat("Gravity g", &r.gravity, 1.0f, 20.0f, "%.2f m/s^2");
    ImGui::SliderFloat("Velocity damping α", &r.alpha, 0.0f, 3.0f, "%.2f /s");
    ImGui::SliderFloat("Capillary length", &r.capillaryLength, 0.0f, 0.2f, "%.3f m");
    ImGui::SliderFloat("Lantern splat", &r.lanternSplat, 0.0f, 2.0f, "%.2f");
    ImGui::SliderFloat("Lantern splat radius", &r.lanternSplatRadius, 0.05f, 2.0f, "%.2f x size");
    ImGui::SliderFloat("Mouse splat radius", &r.mouseSplatRadius, 0.05f, 1.0f, "%.2f m");
    ImGui::SliderFloat("Mouse splat depth", &r.mouseSplatDepth, 0.0f, 0.1f, "%.3f m");
    ImGui::SliderInt("Impulse steps", &r.impulseSteps, 1, 4);
    ImGui::SliderFloat("Ahead distance", &r.aheadDistance, 0.0f, 20.0f, "%.1f m");
    ImGui::SliderFloat("Re-center distance", &r.recenterDistance, 1.0f, 12.0f, "%.1f m");
    ImGui::SliderFloat("Fade width", &r.fadeWidth, 0.0f, 8.0f, "%.1f m");

    ImGui::SeparatorText("iWave");
    const float omega = sim::RippleSim::maxOmega(r.gravity);
    if (s.limited) {
        ImGui::TextColored(kWarn,
                           "ω_max·dt %.3f > %.2f (ω_max %.1f /s); raise α or lower g", s.courant,
                           sim::RippleSim::kMaxOmegaDt, omega);
    } else {
        ImGui::TextColored(kGood, "ω_max·dt %.3f (ω_max %.1f /s, c_ref %.2f m/s)",
                           s.courant, omega, s.speed);
    }
    ImGui::Text("Field %.0f m / %d^2 (%.1f cm/texel)", sim::RippleSim::kFieldSize, sim::RippleSim::kResolution,
                sim::RippleSim::kCellSize * 100.0f);
    if (gfx::gpuTimersAvailable())
        ImGui::Text("GPU %.3f ms, %d steps this frame, %lld ever; readback %.3f ms", s.gpuMs, s.steps, s.stepsEver,
                    s.readbackMs);
    else
        ImGui::Text("GPU n/a, %d steps this frame, %lld ever; readback %.3f ms", s.steps, s.stepsEver, s.readbackMs);
    ImGui::Text("Lantern splats %d, mouse this frame %d (%lld ever), recenters %d", s.lanternSplats, s.mouseSplats,
                s.mouseSplatsEver, s.recenters);
    ImGui::Text("Readback max |h| %.4f m; readbacks %lld (skipped %lld)", s.maxAbs, s.readbacks, s.readbackSkips);
    if (ImGui::Button("Check re-center")) actions.runRippleCheck = true;
    if (check.valid) {
        const ImVec4 col = check.passed() ? kGood : kBad;
        ImGui::TextColored(col, "%s shift (%d, %d): copy %.2e, exposed %.2e, visible %.2e m (%d pts)",
                           check.passed() ? "PASS" : "FAIL", check.shift.x, check.shift.y, check.maxCopyError,
                           check.maxExposed, check.maxVisibleError, check.visiblePoints);
    }
    if (r.enabled && r.showTexture && preview != 0) {
        const float w = ImGui::GetContentRegionAvail().x;
        ImGui::Image(static_cast<ImTextureID>(preview), ImVec2(w, w), ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f));
    }
}

void drawLights(Params::Lights& l, const render::LightStats& s) {
    ImGui::SliderInt("Active lights", &l.count, 0, render::LightBlock::kMaxLights);
    ImGui::SliderFloat("Radius", &l.radius, 0.5f, 12.0f, "%.1f m");
    ImGui::SliderFloat("Selection band", &l.selectBand, 0.1f, 10.0f, "%.1f m");
    ImGui::SliderFloat("Intensity", &l.intensity, 0.0f, 5.0f, "%.3f", ImGuiSliderFlags_Logarithmic);
    hdrColor("Light color", l.color);
    ImGui::SliderFloat("Height", &l.height, 0.0f, 1.2f, "%.2f x size");
    ImGui::SliderFloat("Core radius", &l.coreRadius, 0.01f, 1.0f, "%.2f m");
    ImGui::SliderFloat("Water specular", &l.waterSpecular, 0.0f, 5.0f);
    ImGui::SliderFloat("Water shininess", &l.waterShininess, 10.0f, 4000.0f, "%.0f", ImGuiSliderFlags_Logarithmic);
    ImGui::SliderFloat("On lanterns", &l.onLanterns, 0.0f, 5.0f);
    ImGui::Text("%d active, %d candidates; %.1f .. %.1f m", s.active, s.candidates, s.nearest, s.farthest);
    if (s.cutoff > 0.0f) {
        ImGui::Text("First lantern left out at %.1f m; weight sum %.2f", s.cutoff, s.weightSum);
    } else {
        ImGui::Text("Every candidate is lit; weight sum %.2f", s.weightSum);
    }
    ImGui::Text("Mean intensity %.3f; glow %.3f .. %.3f", s.meanIntensity, s.minFlicker, s.maxFlicker);
}

} // namespace

void DebugUI::setupStyle(float framebufferScale) {
    ImGuiIO& io = ImGui::GetIO();
    // Rasterize at framebuffer resolution and scale back to points so text is crisp on HiDPI screens.
    const float scale = framebufferScale > 0.0f ? framebufferScale : 1.0f;
    ImFontConfig config;
    config.OversampleH = 2;
    // Latin plus Greek for the α and ω labels in the ripple section.
    const ImWchar* ranges = io.Fonts->GetGlyphRangesGreek();
    if (io.Fonts->AddFontFromFileTTF(UI_FONT_PATH, 15.0f * scale, &config, ranges) != nullptr) {
        io.FontGlobalScale = 1.0f / scale;
    } else {
        std::fprintf(stderr, "UI font %s not found; using the built-in ImGui font\n", UI_FONT_PATH);
        io.Fonts->AddFontDefault();
    }

    ImGuiStyle& style = ImGui::GetStyle();
    style = ImGuiStyle{};
    style.WindowPadding = ImVec2(12.0f, 12.0f);
    style.FramePadding = ImVec2(8.0f, 4.0f);
    style.ItemSpacing = ImVec2(8.0f, 6.0f);
    style.ItemInnerSpacing = ImVec2(6.0f, 4.0f);
    style.IndentSpacing = 14.0f;
    style.ScrollbarSize = 10.0f;
    style.GrabMinSize = 10.0f;
    style.WindowBorderSize = 1.0f;
    style.ChildBorderSize = 0.0f;
    style.PopupBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.TabBorderSize = 0.0f;
    style.TabBarBorderSize = 1.0f;
    style.TabBarOverlineSize = 2.0f;
    style.WindowRounding = 10.0f;
    style.ChildRounding = 6.0f;
    style.FrameRounding = 5.0f;
    style.PopupRounding = 6.0f;
    style.ScrollbarRounding = 6.0f;
    style.GrabRounding = 4.0f;
    style.TabRounding = 5.0f;
    style.SeparatorTextBorderSize = 1.0f;
    style.SeparatorTextPadding = ImVec2(0.0f, 4.0f);
    style.CellPadding = ImVec2(4.0f, 2.0f);

    const ImVec4 text(0.91f, 0.92f, 0.94f, 1.00f);
    const ImVec4 textDim(0.55f, 0.58f, 0.65f, 1.00f);
    const ImVec4 window(0.065f, 0.072f, 0.095f, 0.94f);
    const ImVec4 frame(0.13f, 0.14f, 0.18f, 1.00f);
    const ImVec4 frameHover(0.18f, 0.19f, 0.24f, 1.00f);
    const ImVec4 header(0.12f, 0.13f, 0.17f, 1.00f);
    const ImVec4 line(1.00f, 1.00f, 1.00f, 0.08f);

    ImVec4* c = style.Colors;
    c[ImGuiCol_Text] = text;
    c[ImGuiCol_TextDisabled] = textDim;
    c[ImGuiCol_WindowBg] = window;
    c[ImGuiCol_ChildBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_PopupBg] = ImVec4(0.08f, 0.09f, 0.12f, 0.98f);
    c[ImGuiCol_Border] = line;
    c[ImGuiCol_BorderShadow] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_FrameBg] = frame;
    c[ImGuiCol_FrameBgHovered] = frameHover;
    c[ImGuiCol_FrameBgActive] = ImVec4(0.21f, 0.22f, 0.28f, 1.00f);
    c[ImGuiCol_TitleBg] = window;
    c[ImGuiCol_TitleBgActive] = window;
    c[ImGuiCol_TitleBgCollapsed] = window;
    c[ImGuiCol_MenuBarBg] = header;
    c[ImGuiCol_ScrollbarBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_ScrollbarGrab] = ImVec4(1.0f, 1.0f, 1.0f, 0.12f);
    c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(1.0f, 1.0f, 1.0f, 0.20f);
    c[ImGuiCol_ScrollbarGrabActive] = withAlpha(kAccent, 0.60f);
    c[ImGuiCol_CheckMark] = kAccent;
    c[ImGuiCol_SliderGrab] = withAlpha(kAccent, 0.85f);
    c[ImGuiCol_SliderGrabActive] = kAccent;
    c[ImGuiCol_Button] = frame;
    c[ImGuiCol_ButtonHovered] = withAlpha(kAccent, 0.30f);
    c[ImGuiCol_ButtonActive] = withAlpha(kAccent, 0.50f);
    c[ImGuiCol_Header] = header;
    c[ImGuiCol_HeaderHovered] = frameHover;
    c[ImGuiCol_HeaderActive] = withAlpha(kAccent, 0.25f);
    c[ImGuiCol_Separator] = line;
    c[ImGuiCol_SeparatorHovered] = withAlpha(kAccent, 0.50f);
    c[ImGuiCol_SeparatorActive] = kAccent;
    c[ImGuiCol_ResizeGrip] = ImVec4(1.0f, 1.0f, 1.0f, 0.06f);
    c[ImGuiCol_ResizeGripHovered] = withAlpha(kAccent, 0.40f);
    c[ImGuiCol_ResizeGripActive] = kAccent;
    c[ImGuiCol_Tab] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_TabHovered] = frameHover;
    c[ImGuiCol_TabSelected] = frame;
    c[ImGuiCol_TabSelectedOverline] = kAccent;
    c[ImGuiCol_TabDimmed] = c[ImGuiCol_Tab];
    c[ImGuiCol_TabDimmedSelected] = frame;
    c[ImGuiCol_TabDimmedSelectedOverline] = withAlpha(kAccent, 0.50f);
    c[ImGuiCol_PlotLines] = kAccent;
    c[ImGuiCol_PlotLinesHovered] = text;
    c[ImGuiCol_PlotHistogram] = kAccent;
    c[ImGuiCol_PlotHistogramHovered] = text;
    c[ImGuiCol_TableHeaderBg] = header;
    c[ImGuiCol_TableBorderStrong] = line;
    c[ImGuiCol_TableBorderLight] = line;
    c[ImGuiCol_TableRowBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_TableRowBgAlt] = ImVec4(1.0f, 1.0f, 1.0f, 0.03f);
    c[ImGuiCol_TextSelectedBg] = withAlpha(kAccent, 0.30f);
    c[ImGuiCol_NavCursor] = kAccent;
}

void DebugUI::drawToolbar(Params& params, const FrameStats& stats, const std::string& shaderStatus, bool panelOpen,
                          UiActions& actions) {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const float margin = 12.0f;
    ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + margin, viewport->WorkPos.y + topInset_ + margin),
                            ImGuiCond_Always);
    ImGui::Begin("##toolbar", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
    const float gap = ImGui::GetStyle().ItemSpacing.x * 3.0f; // between button groups

    if (toggleButton("Settings", panelOpen)) actions.togglePanel = true;
    tooltip("Show or hide the full settings panel (F1)");
    ImGui::SameLine(0.0f, gap);
    if (ImGui::Button("Reference")) actions.referenceCamera = true;
    tooltip("Reference photo framing (1)");
    ImGui::SameLine();
    if (ImGui::Button("Orbit")) actions.resetOrbitCamera = true;
    tooltip("Reset the orbit view");
    ImGui::SameLine();
    if (ImGui::Button("High")) actions.highCamera = true;
    tooltip("High overview of the lantern field");
    ImGui::SameLine();
    if (ImGui::Button("Follow")) actions.followLantern = true;
    tooltip("Follow one lantern up close");
    ImGui::SameLine(0.0f, gap);
    // Fixed width, so the row does not shift when the label changes.
    if (ImGui::Button(params.scene.paused ? "Resume" : "Pause", ImVec2(ImGui::GetFontSize() * 4.5f, 0.0f))) {
        params.scene.paused = !params.scene.paused;
    }
    tooltip("Pause or resume the simulation (Space)");
    ImGui::SameLine();
    if (ImGui::Button("Capture")) actions.saveScreenshot = true;
    tooltip("Save a screenshot to docs/screenshots/, toolbar and panel included (F12)");
    ImGui::SameLine();
    if (ImGui::Button("Reload")) actions.reloadShaders = true;
    if (shaderStatus.empty()) {
        tooltip("Reload shaders from disk (F5)");
    } else {
        ImGui::SetItemTooltip("Reload shaders from disk (F5)\nLast reload: %s", shaderStatus.c_str());
    }
    ImGui::SameLine(0.0f, gap);
    const ImVec4 fpsColor = stats.fps >= 55.0f ? kGood : (stats.fps >= 30.0f ? kWarn : kBad);
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(fpsColor, "%.0f fps", stats.fps);

    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("Show");
    viewToggle("Flow arrows", params.flow.showArrows, "Arrows of the surface current");
    viewToggle("Trails", params.flow.showTrails, "Recent paths of the lanterns");
    viewToggle("Collisions", params.lanternPhysics.showCollisionCircles, "Lantern collision circles");
    viewToggle("Wireframe", params.rendering.wireframeWater, "Water mesh as wireframe");
    viewToggle("Grid", params.rendering.showGrid, "Debug grid on the water plane");
    viewToggle("Reflection", params.reflection.enabled, "Planar reflection of the lanterns");
    viewToggle("Fire", params.fire.enabled, "Flame particles");
    viewToggle("Smoke", params.smoke.enabled, "Smoke particles");

    // From the last row, not the window size: an auto-resizing window has no size on its first frame.
    toolbarBottom_ = ImGui::GetItemRectMax().y + ImGui::GetStyle().WindowPadding.y;
    ImGui::End();
}

void DebugUI::draw(Params& params, const UiInputs& in, UiActions& actions) {
    const FrameStats& stats = in.stats;
    const gfx::Camera& camera = in.camera;
    const sim::LanternStats& lanterns = in.lanterns;
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const float margin = 12.0f;
    const float top = std::max(viewport->WorkPos.y + topInset_, toolbarBottom_) + margin;
    toolbarBottom_ = 0.0f;
    ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + margin, top), ImGuiCond_FirstUseEver);
    const float width = std::min(400.0f, viewport->WorkSize.x * 0.6f); // leave the scene visible on small windows
    ImGui::SetNextWindowSize(ImVec2(width, viewport->WorkPos.y + viewport->WorkSize.y - margin - top),
                             ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(ImVec2(300.0f, 200.0f), ImVec2(FLT_MAX, FLT_MAX));
    ImGui::Begin("Lanterns", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar);

    // Header: title and simulation speed. Pause, capture and reload are on the toolbar.
    ImGui::TextColored(kAccent, "Floating Lanterns");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
    ImGui::SliderFloat("##timescale", &params.scene.timeScale, 0.0f, 3.0f, "speed %.2fx");
    tooltip("Simulation time scale");
    if (!in.shaderStatus.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextWrapped("%s", in.shaderStatus.c_str());
        ImGui::PopStyleColor();
    }
    ImGui::Spacing();

    const int demoFocus = params.demoUiFocus;
    auto tabFlags = [demoFocus](int focusId) {
        return demoFocus != 0 && demoFocus == focusId ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
    };
    // A section whose header "Reset" restores Params defaults for that struct. Its widgets get their
    // own ID scope, so two sections in one tab can both have, say, an "Enabled" checkbox; with one
    // shared ID, ImGui would drive both from a click on either.
    auto resettable = [demoFocus](const char* label, bool defaultOpen, int focusId, auto& value, auto&& body) {
        bool reset = false;
        if (section(label, defaultOpen, focusId, demoFocus, &reset)) {
            ImGui::PushID(label);
            body();
            ImGui::PopID();
        }
        if (reset) value = std::decay_t<decltype(value)>{};
    };
    // Tab bodies scroll in a child window; labels get a fixed column so long names are not cut off.
    auto beginBody = [] {
        ImGui::BeginChild("body", ImVec2(0.0f, 0.0f));
        ImGui::PushItemWidth(-ImGui::GetFontSize() * 10.0f);
    };
    auto endBody = [] {
        ImGui::PopItemWidth();
        ImGui::EndChild();
    };

    if (!ImGui::BeginTabBar("tabs", ImGuiTabBarFlags_FittingPolicyResizeDown)) {
        ImGui::End();
        return;
    }

    if (ImGui::BeginTabItem("Overview")) {
        beginBody();
        if (section("Performance", true, 0, demoFocus, nullptr)) {
            const float maxMs = *std::max_element(stats.frameMsHistory.begin(), stats.frameMsHistory.end());
            char overlay[32];
            std::snprintf(overlay, sizeof(overlay), "frame time, peak %.1f ms", maxMs);
            ImGui::PlotLines("##frametime", stats.frameMsHistory.data(), FrameStats::kHistory, stats.historyOffset,
                             overlay, 0.0f, std::max(maxMs, 20.0f), ImVec2(-1.0f, 56.0f));
            if (beginStatTable("perf")) {
                statRow("Frame", "%.1f fps (%.2f ms)", stats.fps, stats.frameMs);
                if (gfx::gpuTimersAvailable()) {
                    statRow("GPU scene", "%.3f ms", stats.sceneGpuMs);
                    statRow("GPU post", "%.3f ms", stats.postGpuMs);
                    statRow("GPU reflection", "%.3f ms", stats.reflectionGpuMs);
                    statRow("GPU ripples", "%.3f ms", stats.rippleGpuMs);
                } else {
                    statRow("GPU", "n/a (this browser has no GPU timer queries)");
                }
                statRow("Simulation", "%d steps, %.3f ms (lanterns %.3f ms/step)", stats.substeps, stats.simMs,
                        lanterns.stepMs);
                statRow("Fire / smoke", "%.3f / %.3f ms, upload %.3f ms", stats.fireMs, stats.smokeMs,
                        stats.particlePrepareMs);
                statRow("Draw calls", "%d (+ ImGui)", stats.drawCalls);
                statRow("Water grid", "%d verts, %d tris", stats.waterVertices, stats.waterTriangles);
                statRow("Lanterns", "%d simulated, %d drawn", lanterns.count, stats.lanternInstances);
                statRow("Lights", "%d active", in.lights.active);
                statRow("LOD", "near %d, mid %d, far %d", stats.lodNear, stats.lodMid, stats.lodFar);
                statRow("Particles", "%d / %d alive", stats.particlesAlive, stats.particleCapacity);
                statRow("Sprites", "fire %d, smoke %d, glow %d", stats.fireInstances, stats.smokeInstances,
                        stats.farGlowInstances);
                statRow("Flow arrows", "%d", stats.flowArrows);
                statRow("Sim time", "%.2f s (%lld steps)", stats.simTime, stats.totalSteps);
                statRow("Framebuffer", "%dx%d (window %dx%d)", stats.framebufferW, stats.framebufferH,
                        stats.windowW, stats.windowH);
                ImGui::EndTable();
            }
        }

        bool resetScene = false;
        if (section("Scene", true, -1, demoFocus, &resetScene)) {
            ImGui::SliderInt("Lantern count", &params.lanterns.count, 20, 500);
            int lanternSeed = static_cast<int>(params.lanterns.seed);
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7.0f);
            if (ImGui::InputInt("Seed", &lanternSeed)) params.lanterns.seed = static_cast<unsigned>(std::max(lanternSeed, 0));
            ImGui::SameLine();
            if (ImGui::Button("Respawn all")) actions.respawnLanterns = true;
            ImGui::SliderFloat("Sun height", &params.scene.sunElevationDeg, -5.0f, 60.0f, "%.1f deg");
            ImGui::SliderFloat("Sun angle", &params.scene.sunAzimuthDeg, -180.0f, 180.0f, "%.1f deg");
        }
        if (resetScene) {
            params.scene = Params::Scene{};
            params.lanterns.count = Params::Lanterns{}.count;
            params.lanterns.seed = Params::Lanterns{}.seed;
        }

        resettable("Camera", true, -1, params.camera, [&] {
            int mode = camera.mode() == gfx::CameraMode::Orbit ? 0 : 1;
            int newMode = mode;
            ImGui::RadioButton("Orbit mode", &newMode, 0);
            ImGui::SameLine();
            ImGui::RadioButton("Fly mode", &newMode, 1);
            if (newMode != mode) actions.toggleCameraMode = true;
            ImGui::SliderFloat("FOV", &params.camera.fovDeg, 20.0f, 100.0f, "%.0f deg");
            ImGui::SliderFloat("Fly speed", &params.camera.flySpeed, 0.5f, 200.0f, "%.1f m/s",
                               ImGuiSliderFlags_Logarithmic);
            ImGui::SliderFloat("Look sensitivity", &params.camera.lookSensitivity, 0.001f, 0.02f, "%.4f");
            const glm::vec3 p = camera.position();
            if (beginStatTable("camera")) {
                statRow("Position", "%.2f, %.2f, %.2f", p.x, p.y, p.z);
                statRow("Yaw / pitch", "%.1f / %.1f deg", glm::degrees(camera.yaw()), glm::degrees(camera.pitch()));
                ImGui::EndTable();
            }
        });
        endBody();
        ImGui::EndTabItem();
    }

    if (ImGui::BeginTabItem("Water", nullptr, tabFlags(3))) {
        beginBody();
        resettable("Waves", true, 3, params.waves, [&] { drawWaves(params.waves, in.waves, in.waveCheck, actions); });
        resettable("Ripples", false, -1, params.ripples,
                   [&] { drawRipples(params.ripples, in.ripples, in.rippleCheck, in.rippleTexture, actions); });
        resettable("Reflection", false, -1, params.reflection,
                   [&] { drawReflection(params.reflection, stats, in.reflectionTexture); });
        endBody();
        ImGui::EndTabItem();
    }

    if (ImGui::BeginTabItem("Lanterns", nullptr, tabFlags(2))) {
        beginBody();
        resettable("Physics", true, -1, params.lanternPhysics,
                   [&] { drawLanternPhysics(params.lanternPhysics, params.lanterns, lanterns); });
        resettable("Flow", false, 2, params.flow, [&] { drawFlow(params.flow, in.flow, lanterns, in.flowCheck, actions); });
        resettable("Look", false, -1, params.lanternLook, [&] { drawLanternLook(params.lanternLook); });
        resettable("Lights", false, -1, params.lights, [&] { drawLights(params.lights, in.lights); });
        endBody();
        ImGui::EndTabItem();
    }

    if (ImGui::BeginTabItem("Fire", nullptr, tabFlags(1))) {
        beginBody();
        resettable("Fire", true, 1, params.fire, [&] { drawFire(params.fire, stats, in.fire); });
        resettable("Smoke", false, -1, params.smoke, [&] { drawSmoke(params.smoke, stats, in.smoke); });
        resettable("Flicker", false, -1, params.flicker, [&] { drawFlicker(params.flicker, lanterns, in.fire); });
        resettable("Level of detail", false, -1, params.lod, [&] { drawLod(params.lod, stats, in.lod); });
        endBody();
        ImGui::EndTabItem();
    }

    if (ImGui::BeginTabItem("Sky")) {
        beginBody();
        resettable("Sky", true, -1, params.sky, [&] { drawSky(params.sky); });
        resettable("Shoreline", false, -1, params.shore, [&] { drawShore(params.shore); });
        endBody();
        ImGui::EndTabItem();
    }

    if (ImGui::BeginTabItem("Render")) {
        beginBody();
        Params::Rendering& r = params.rendering;
        resettable("Rendering", true, -1, r, [&] {
            ImGui::SeparatorText("Tone and bloom");
            ImGui::SliderFloat("Exposure", &r.exposure, 0.05f, 8.0f, "%.2f", ImGuiSliderFlags_Logarithmic);
            ImGui::SliderFloat("Bloom strength", &r.bloomStrength, 0.0f, 3.0f);
            ImGui::SliderFloat("Bloom threshold", &r.bloomThreshold, 0.0f, 5.0f);
            ImGui::SliderFloat("Bloom knee", &r.bloomKnee, 0.0f, 2.0f);
            ImGui::SliderFloat("Bloom radius", &r.bloomRadius, 0.5f, 3.0f);
            ImGui::SliderFloat("Vignette", &r.vignette, 0.0f, 1.0f);
            ImGui::SliderFloat("Fog density", &r.fogDensity, 0.0f, 0.003f, "%.5f /m");
            ImGui::SeparatorText("Water shading");
            hdrColor("Deep water", r.waterDeepColor);
            ImGui::SliderFloat("Fresnel F0", &r.fresnelF0, 0.0f, 0.2f, "%.3f");
            ImGui::SliderFloat("Sun in reflection", &r.reflectionSunScale, 0.0f, 1.0f);
            ImGui::SliderFloat("Sun specular", &r.sunSpecIntensity, 0.0f, 50.0f);
            ImGui::SliderFloat("Sun glow", &r.sunGlowIntensity, 0.0f, 5.0f);
            if (ImGui::TreeNode("Water roughness")) {
                ImGui::SliderFloat("Slope variance base", &r.slopeVarianceBase, 0.0f, 0.05f, "%.4f");
                ImGui::SliderFloat("Filtered-wave scale", &r.slopeVarianceScale, 0.0f, 4.0f);
                ImGui::SliderFloat("Distance variance", &r.slopeVarianceDistance, 0.0f, 0.0002f, "%.6f /m");
                ImGui::SliderFloat("Sky rough scale", &r.skyRoughScale, 0.0f, 40.0f);
                ImGui::SliderFloat("Reflection mip scale", &r.reflectionMipScale, 0.0f, 48.0f);
                ImGui::SliderFloat("Reflection aniso", &r.reflectionAniso, 0.0f, 8.0f);
                ImGui::TreePop();
            }
            if (ImGui::TreeNode("Horizon fill")) {
                ImGui::Checkbox("Far water pass", &r.farWater);
                ImGui::SliderFloat("Mesh edge fade start", &r.meshEdgeFadeStart, 0.5f, 0.99f, "%.2f");
                ImGui::SliderFloat("Horizon fog strength", &r.horizonFogStrength, 0.0f, 1.0f);
                ImGui::SliderFloat("Horizon fog angle", &r.horizonFogAngleDeg, 0.5f, 12.0f, "%.1f deg");
                ImGui::TreePop();
            }
            if (ImGui::TreeNode("Water lighting")) {
                hdrColor("Crest SSS color", r.waterSssColor);
                ImGui::SliderFloat("SSS strength", &r.waterSssStrength, 0.0f, 2.0f);
                ImGui::SliderFloat("SSS backlit power", &r.waterSssPower, 0.5f, 8.0f);
                ImGui::SliderFloat("SSS crest power", &r.waterSssCrestPower, 0.5f, 6.0f);
                hdrColor("Deep nadir color", r.waterDeepNadirColor);
                ImGui::SliderFloat("Nadir mix", &r.waterDeepNadirStrength, 0.0f, 1.0f);
                ImGui::SliderFloat("Nadir power", &r.waterDeepNadirPower, 0.5f, 4.0f);
                ImGui::SliderFloat("Nadir fade", &r.waterDeepNadirFadeM, 10.0f, 300.0f, "%.0f m");
                ImGui::SliderFloat("Specular AA scale", &r.specularAaScale, 0.0f, 4.0f);
                ImGui::SliderFloat("Specular AA clamp", &r.specularAaClamp, 0.0f, 0.2f, "%.3f");
                ImGui::TreePop();
            }
            if (ImGui::TreeNode("Water grid (rebuilds mesh)")) {
                ImGui::SliderFloat("Cell size", &r.waterCellSize, 0.05f, 2.0f, "%.3f m", ImGuiSliderFlags_Logarithmic);
                ImGui::SliderInt("Inner cells", &r.waterInnerCells, 16, 1024);
                ImGui::SliderFloat("Ring stretch", &r.waterRingStretch, 0.5f, 8.0f);
                ImGui::SliderFloat("Half-size", &r.waterHalfSize, 100.0f, 5000.0f, "%.0f m");
                ImGui::TreePop();
            }
            ImGui::SeparatorText("Debug");
            ImGui::Checkbox("Wireframe water", &r.wireframeWater);
            ImGui::SameLine();
            ImGui::Checkbox("Show grid", &r.showGrid);
            ImGui::SameLine();
            ImGui::Checkbox("VSync", &r.vsync);
        });
        endBody();
        ImGui::EndTabItem();
    }

    ImGui::EndTabBar();
    ImGui::End();
}
