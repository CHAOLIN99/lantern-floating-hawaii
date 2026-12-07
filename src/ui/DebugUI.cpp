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
#include "ui/ParamSchema.h"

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

// The Params the panel is drawing right now, so edit() can find a field's schema entry by address.
const Params* gEditParams = nullptr;

struct EditScope {
    explicit EditScope(const Params& p) { gEditParams = &p; }
    ~EditScope() { gEditParams = nullptr; }
    EditScope(const EditScope&) = delete;
    EditScope& operator=(const EditScope&) = delete;
};

// The schema kind that matches T. Any other T is a compile error: the address lookup alone cannot
// tell a float from an int at the same offset.
template <typename T> constexpr ui::ParamKind kindOf() {
    if constexpr (std::is_same_v<T, float>) return ui::ParamKind::Float;
    else if constexpr (std::is_same_v<T, int>) return ui::ParamKind::Int;
    else if constexpr (std::is_same_v<T, bool>) return ui::ParamKind::Bool;
    else if constexpr (std::is_same_v<T, glm::vec3>) return ui::ParamKind::Color;
    else if constexpr (std::is_same_v<T, unsigned>) return ui::ParamKind::Seed;
    else {
        static_assert(sizeof(T) == 0, "edit() only accepts float, int, bool, glm::vec3 or unsigned");
        return ui::ParamKind::Float;
    }
}

// One control for a Params field, drawn as its schema entry (ui/ParamSchema.cpp) describes it.
// `expected` is the C++ type's kind; a different kind in the table is shown as an error, not drawn.
bool editField(void* field, ui::ParamKind expected) {
    const ui::ParamInfo* info = gEditParams != nullptr ? ui::findParam(*gEditParams, field) : nullptr;
    if (info == nullptr) {
        ImGui::TextColored(kBad, "Control missing from the parameter schema");
        return false;
    }
    if (info->kind != expected) {
        ImGui::TextColored(kBad, "Control has the wrong kind in the parameter schema");
        return false;
    }
    switch (info->kind) {
    case ui::ParamKind::Float:
        return ImGui::SliderFloat(info->label, static_cast<float*>(field), static_cast<float>(info->min),
                                  static_cast<float>(info->max), info->format,
                                  info->logarithmic ? ImGuiSliderFlags_Logarithmic : ImGuiSliderFlags_None);
    case ui::ParamKind::Int:
        return ImGui::SliderInt(info->label, static_cast<int*>(field), static_cast<int>(info->min),
                                static_cast<int>(info->max), info->format,
                                info->logarithmic ? ImGuiSliderFlags_Logarithmic : ImGuiSliderFlags_None);
    case ui::ParamKind::Bool: return ImGui::Checkbox(info->label, static_cast<bool*>(field));
    case ui::ParamKind::Color: return hdrColor(info->label, *static_cast<glm::vec3*>(field));
    case ui::ParamKind::Seed: {
        unsigned& value = *static_cast<unsigned*>(field);
        int seed = static_cast<int>(value);
        if (!ImGui::InputInt(info->label, &seed)) return false;
        value = static_cast<unsigned>(std::max(seed, 0));
        return true;
    }
    }
    return false;
}

template <typename T> bool edit(T& field) { return editField(&field, kindOf<T>()); }
void drawSky(Params::Sky& s) {
    ImGui::SeparatorText("Gradient");
    edit(s.horizonColor);
    edit(s.midColor);
    edit(s.topColor);
    edit(s.midElevationDeg);
    edit(s.topElevationDeg);
    edit(s.antiSunHorizon);
    ImGui::SeparatorText("Sun");
    edit(s.sunColor);
    edit(s.sunDiscIntensity);
    edit(s.sunDiscRadiusDeg);
    edit(s.haloIntensity);
    edit(s.haloPower);
    edit(s.glowIntensity);
    edit(s.glowPower);
    ImGui::SeparatorText("Clouds");
    edit(s.cloudLowDeg);
    edit(s.cloudHighDeg);
    edit(s.cloudLowFadeDeg);
    edit(s.cloudHighFadeDeg);
    edit(s.cloudCoverage);
    edit(s.cloudSoftness);
    edit(s.cloudScale);
    edit(s.cloudCurvature);
    edit(s.cloudSpeed);
    edit(s.cloudColor);
    edit(s.cloudEdgeGlow);
    edit(s.cloudUnderGlow);
}

void drawShore(Params::Shore& s) {
    ImGui::SeparatorText("Layout (rebuilds mesh)");
    edit(s.seed);
    edit(s.startAzimuthDeg);
    edit(s.endAzimuthDeg);
    edit(s.startDistance);
    edit(s.endDistance);
    edit(s.maxHeightDeg);
    edit(s.lightCount);
    ImGui::SeparatorText("Look");
    edit(s.baseColor);
    edit(s.crestColor);
    edit(s.haze);
    edit(s.lightColor);
    edit(s.lightIntensity);
    edit(s.lightSizePx);
    edit(s.lightFlicker);
    edit(s.lightFlickerSpeed);
}

void drawWaves(Params::Waves& w, const sim::WaveModel& model, const render::WaveCheckResult& check,
               UiActions& actions) {
    edit(w.amplitudeScale);
    edit(w.wavelengthScale);
    edit(w.windDirDeg);
    edit(w.spreadDeg);
    edit(w.steepness);
    edit(w.count);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7.0f);
    edit(w.seed);
    ImGui::SameLine();
    if (ImGui::Button("Randomize")) ++w.seed;
    ImGui::Text("sum(Q k A) = %.3f%s", model.steepnessSum(),
                model.steepnessClamped() ? "  (Q clamped to keep <= 0.6)" : "");

    if (ImGui::TreeNode("JONSWAP spectrum and fade")) {
        edit(w.windSpeed);
        edit(w.jonswapGamma);
        edit(w.spectrumScale);
        edit(w.minWavelength);
        edit(w.maxWavelength);
        edit(w.minAmplitude);
        edit(w.maxAmplitude);
        edit(w.wavelengthJitter);
        edit(w.fadeStartWavelengths);
        edit(w.fadeEndWavelengths);
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("Detail normals")) {
        edit(w.detailNormals);
        edit(w.detailStrength);
        edit(w.detailVariance);
        edit(w.detailFadeStart);
        edit(w.detailFadeEnd);
        edit(w.detailScale0);
        edit(w.detailScale1);
        edit(w.detailScale2);
        edit(w.detailAngle0Deg);
        edit(w.detailAngle1Deg);
        edit(w.detailAngle2Deg);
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
    edit(w.showMarkers);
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
    edit(f.driftSpeed);
    edit(f.driftDirDeg);
    edit(f.curlStrength);
    edit(f.curlFrequency);
    edit(f.curlTimeScale);
    edit(f.curlSeed);
    edit(f.stokesMultiplier);
    const glm::vec2 st = flow.stokes();
    const glm::vec2 u = flow.uniformVelocity();
    ImGui::Text("Stokes drift %.4f m/s (%.0f deg); uniform current %.4f m/s", glm::length(st),
                glm::degrees(std::atan2(st.x, -st.y)), glm::length(u));
    ImGui::Text("Lanterns: |v - uniform| rms %.3f m/s; yaw rate mean %.2f, max %.2f deg/s", lanterns.swirlRms,
                lanterns.meanYawRateDeg, lanterns.maxYawRateDeg);

    edit(f.showArrows);
    ImGui::SameLine();
    edit(f.showTrails);
    if (ImGui::TreeNode("Arrow grid")) {
        edit(f.arrowSpacing);
        edit(f.arrowExtent);
        edit(f.arrowSeconds);
        edit(f.arrowFadeDistance);
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("Trails")) {
        edit(f.trailSeconds);
        edit(f.trailInterval);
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
    edit(p.buoyancyK);
    edit(p.buoyancyDamping);
    edit(p.draft);
    edit(p.tiltK);
    edit(p.tiltDamping);
    edit(p.tiltLimitDeg);
    edit(p.tiltRefSize);
    ImGui::SeparatorText("Drift");
    edit(p.drag);
    edit(p.wanderSpeed);
    edit(p.wanderFrequency);
    edit(p.yawSpin);
    edit(p.yawDamping);
    ImGui::SeparatorText("Collisions");
    edit(p.collisions);
    ImGui::SameLine();
    edit(p.showCollisionCircles);
    edit(p.collisionIterations);
    edit(p.collisionRadius);
    edit(p.restitution);

    if (ImGui::TreeNode("Spawning and recycling")) {
        if (resetButton("lanterns")) {
            const int count = l.count;
            const unsigned seed = l.seed;
            l = Params::Lanterns{};
            l.count = count;
            l.seed = seed;
        }
        edit(l.minSize);
        edit(l.maxSize);
        edit(l.farSizeScale);
        edit(l.stripLength);
        edit(l.stripWidth);
        edit(l.stripBack);
        edit(l.spawnNear);
        edit(l.spawnFalloff);
        edit(l.entryDepth);
        edit(l.spawnWedgeHalfWidth);
        edit(l.spawnWedgeSlope);
        edit(l.minLife);
        edit(l.meanLife);
        edit(l.fadeTime);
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
    edit(l.paperCream);
    edit(l.paperOrange);
    edit(l.candleColor);
    edit(l.glow);
    edit(l.glowRadius);
    edit(l.glowVariation);
    edit(l.paperAlpha);
    edit(l.paperAlphaNearFlame);
    edit(l.flameWindow);
    edit(l.flameSpotBoost);
    edit(l.flameBloom);
    edit(l.paperAlbedo);
    edit(l.fibre);
    ImGui::SeparatorText("Wood and light");
    edit(l.floatColor);
    edit(l.woodGrain);
    edit(l.wetDarkening);
    edit(l.frameColor);
    edit(l.cordColor);
    edit(l.blossomColor);
    edit(l.leafColor);
    edit(l.candleWaxColor);
    edit(l.ambient);
    edit(l.sunDiffuse);
    edit(l.candleOnWood);
}

void drawLod(Params::Lod& lod, const FrameStats& stats, const fx::LodStats& s) {
    edit(lod.nearCount);
    edit(lod.midCount);
    edit(lod.blendTime);
    edit(lod.midSpawnRate);
    edit(lod.midSpriteScale);
    ImGui::SeparatorText("Far glow billboard");
    edit(lod.farGlowSize);
    edit(lod.farGlowIntensity);
    edit(lod.farGlowColor);
    ImGui::SeparatorText("Readout");
    ImGui::Text("Active: near %d, mid %d, far %d (targets %d / %d / %d)", s.nearCount, s.midCount, s.farCount,
                s.targetNear, s.targetMid, s.targetFar);
    ImGui::Text("Sprites: fire %d, smoke %d, far glow %d", stats.fireInstances, stats.smokeInstances,
                stats.farGlowInstances);
}

void drawFire(Params::Fire& f, const FrameStats& stats, const fx::FireStats& fire) {
    edit(f.enabled);
    edit(f.flameSize);
    edit(f.spawnRate);
    edit(f.lifeMin);
    edit(f.lifeMax);
    edit(f.turbulence);
    edit(f.buoyancy);
    edit(f.haloSize);
    edit(f.haloIntensity);
    edit(f.capacity);
    if (ImGui::TreeNode("Motion")) {
        edit(f.upSpeedMin);
        edit(f.upSpeedMax);
        edit(f.sideSpeed);
        edit(f.wickRadius);
        edit(f.turbulenceFrequency);
        edit(f.turbulenceSpeed);
        edit(f.centerPull);
        edit(f.sideDrag);
        edit(f.spriteSize);
        edit(f.growth);
        edit(f.topFraction);
        edit(f.topAgeRate);
        edit(f.containmentCore);
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("Color over life")) {
        edit(f.color0);
        edit(f.color1);
        edit(f.color2);
        edit(f.color3);
        edit(f.stop1);
        edit(f.stop2);
        edit(f.intensity);
        edit(f.stretch);
        edit(f.softDistance);
        edit(f.minPixels);
        ImGui::TreePop();
    }
    ui::keepFireOrdered(f);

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
    edit(s.enabled);
    edit(s.spawnRate);
    edit(s.lifeMin);
    edit(s.lifeMax);
    edit(s.riseSpeed);
    edit(s.drag);
    edit(s.windStrength);
    edit(s.turbulence);
    edit(s.size0);
    edit(s.size1);
    edit(s.maxAlpha);
    edit(s.color);
    if (ImGui::TreeNode("Motion detail")) {
        edit(s.turbulenceFrequency);
        edit(s.turbulenceSpeed);
        edit(s.stretch);
        edit(s.softDistance);
        edit(s.minPixels);
        ImGui::TreePop();
    }
    ui::keepSmokeOrdered(s);
    ImGui::SeparatorText("Readout");
    ImGui::Text("%d smoke alive, %d sprites, %d lanterns emitting; sim %.3f ms/frame", smoke.alive,
                stats.smokeInstances, smoke.emitting, stats.smokeMs);
}

void drawFlicker(Params::Flicker& f, const sim::LanternStats& s, const fx::FireStats& fire) {
    edit(f.base);
    edit(f.amplitude);
    edit(f.speed);
    edit(f.gustIntervalMin);
    edit(f.gustIntervalMax);
    edit(f.gustDuration);
    edit(f.gustDepth);
    edit(f.glowSmoothing);
    ui::keepFlickerOrdered(f);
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
    edit(r.enabled);
    ImGui::SameLine();
    edit(r.showTexture);
    edit(r.resolutionScale);
    edit(r.clipOffset);
    edit(r.distortH);
    edit(r.distortV);
    edit(r.blurH);
    edit(r.blurV);
    edit(r.strength);
    edit(r.minFresnel);
    if (gfx::gpuTimersAvailable())
        ImGui::Text("Target %dx%d, GPU %.3f ms", stats.reflectionW, stats.reflectionH, stats.reflectionGpuMs);
    else
        ImGui::Text("Target %dx%d, GPU n/a", stats.reflectionW, stats.reflectionH);
    if (r.enabled && r.showTexture && texture != 0 && stats.reflectionW > 0) {
        const float w = ImGui::GetContentRegionAvail().x;
        const float h = w * static_cast<float>(stats.reflectionH) / static_cast<float>(stats.reflectionW);
        // The mirrored camera's image is upside down. Unlike the other previews, these UVs keep the GL
        // texture flipped, which shows it upright.
        ImGui::Image(static_cast<ImTextureID>(texture), ImVec2(w, h), ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f));
    }
}

void drawRipples(Params::Ripples& r, const sim::RippleStats& s, const sim::RippleShiftCheck& check,
                 unsigned preview, UiActions& actions) {
    edit(r.enabled);
    ImGui::SameLine();
    edit(r.feedLanterns);
    ImGui::SameLine();
    edit(r.showTexture);
    edit(r.gravity);
    edit(r.alpha);
    edit(r.capillaryLength);
    edit(r.lanternSplat);
    edit(r.lanternSplatRadius);
    edit(r.mouseSplatRadius);
    edit(r.mouseSplatDepth);
    edit(r.impulseSteps);
    edit(r.aheadDistance);
    edit(r.recenterDistance);
    edit(r.fadeWidth);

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
    edit(l.count);
    edit(l.radius);
    edit(l.selectBand);
    edit(l.intensity);
    edit(l.color);
    edit(l.height);
    edit(l.coreRadius);
    edit(l.waterSpecular);
    edit(l.waterShininess);
    edit(l.onLanterns);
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
    const EditScope editScope(params);

    // Pause, capture and reload are on the toolbar.
    ImGui::TextColored(kAccent, "Floating Lanterns");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
    if (const ui::ParamInfo* speed = ui::findParam("scene.timeScale")) // the range comes from the schema
        ImGui::SliderFloat("##timescale", &params.scene.timeScale, static_cast<float>(speed->min),
                           static_cast<float>(speed->max), "speed %.2fx");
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
                if (stats.sceneW != stats.framebufferW || stats.sceneH != stats.framebufferH) {
                    statRow("Framebuffer", "%dx%d, scene %dx%d (window %dx%d)", stats.framebufferW,
                            stats.framebufferH, stats.sceneW, stats.sceneH, stats.windowW, stats.windowH);
                } else {
                    statRow("Framebuffer", "%dx%d (window %dx%d)", stats.framebufferW, stats.framebufferH,
                            stats.windowW, stats.windowH);
                }
                ImGui::EndTable();
            }
        }

        bool resetScene = false;
        if (section("Scene", true, -1, demoFocus, &resetScene)) {
            edit(params.lanterns.count);
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7.0f);
            edit(params.lanterns.seed);
            ImGui::SameLine();
            if (ImGui::Button("Respawn all")) actions.respawnLanterns = true;
            edit(params.scene.sunElevationDeg);
            edit(params.scene.sunAzimuthDeg);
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
            edit(params.camera.fovDeg);
            edit(params.camera.flySpeed);
            edit(params.camera.lookSensitivity);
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
            edit(r.exposure);
            edit(r.bloomStrength);
            edit(r.bloomThreshold);
            edit(r.bloomKnee);
            edit(r.bloomRadius);
            edit(r.vignette);
            edit(r.fogDensity);
            ImGui::SeparatorText("Water shading");
            edit(r.waterDeepColor);
            edit(r.fresnelF0);
            edit(r.reflectionSunScale);
            edit(r.sunSpecIntensity);
            edit(r.sunGlowIntensity);
            if (ImGui::TreeNode("Water roughness")) {
                edit(r.slopeVarianceBase);
                edit(r.slopeVarianceScale);
                edit(r.slopeVarianceDistance);
                edit(r.skyRoughScale);
                edit(r.reflectionMipScale);
                edit(r.reflectionAniso);
                ImGui::TreePop();
            }
            if (ImGui::TreeNode("Horizon fill")) {
                edit(r.farWater);
                edit(r.meshEdgeFadeStart);
                edit(r.horizonFogStrength);
                edit(r.horizonFogAngleDeg);
                ImGui::TreePop();
            }
            if (ImGui::TreeNode("Water lighting")) {
                edit(r.waterSssColor);
                edit(r.waterSssStrength);
                edit(r.waterSssPower);
                edit(r.waterSssCrestPower);
                edit(r.waterDeepNadirColor);
                edit(r.waterDeepNadirStrength);
                edit(r.waterDeepNadirPower);
                edit(r.waterDeepNadirFadeM);
                edit(r.specularAaScale);
                edit(r.specularAaClamp);
                ImGui::TreePop();
            }
            if (ImGui::TreeNode("Water grid (rebuilds mesh)")) {
                edit(r.waterCellSize);
                edit(r.waterInnerCells);
                edit(r.waterRingStretch);
                edit(r.waterHalfSize);
                ImGui::TreePop();
            }
            ImGui::SeparatorText("Debug");
            edit(r.wireframeWater);
            ImGui::SameLine();
            edit(r.showGrid);
            ImGui::SameLine();
            edit(r.vsync);
        });
        endBody();
        ImGui::EndTabItem();
    }

    ImGui::EndTabBar();
    ImGui::End();
}
