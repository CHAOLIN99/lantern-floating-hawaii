#include "ui/DebugUI.h"

#include "fx/FireEmitter.h"
#include "fx/LodManager.h"
#include "fx/SmokeEmitter.h"
#include "gfx/Camera.h"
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
#include <cstdio>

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

void drawWaves(Params::Waves& w, const sim::WaveModel& model, const render::WaveCheckResult& check,
               UiActions& actions) {
    if (resetButton("waves")) w = Params::Waves{};
    ImGui::SliderFloat("Amplitude scale", &w.amplitudeScale, 0.0f, 3.0f);
    ImGui::SliderFloat("Wavelength scale", &w.wavelengthScale, 0.25f, 3.0f);
    ImGui::SliderFloat("Wind direction", &w.windDirDeg, -180.0f, 180.0f, "%.0f deg");
    ImGui::SliderFloat("Direction spread", &w.spreadDeg, 0.0f, 90.0f, "%.0f deg");
    ImGui::SliderFloat("Steepness Q", &w.steepness, 0.0f, 1.0f);
    ImGui::SliderInt("Wave count", &w.count, 1, sim::WaveModel::kMaxWaves);
    int seed = static_cast<int>(w.seed);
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
        ImGui::SliderFloat("Scale 0", &w.detailScale0, 0.05f, 2.0f, "%.2f /m");
        ImGui::SliderFloat("Scale 1", &w.detailScale1, 0.1f, 4.0f, "%.2f /m");
        ImGui::SliderFloat("Scale 2", &w.detailScale2, 0.2f, 8.0f, "%.2f /m");
        ImGui::SliderFloat("Speed 0", &w.detailSpeed0, 0.0f, 0.3f, "%.3f m/s");
        ImGui::SliderFloat("Speed 1", &w.detailSpeed1, 0.0f, 0.3f, "%.3f m/s");
        ImGui::SliderFloat("Speed 2", &w.detailSpeed2, 0.0f, 0.3f, "%.3f m/s");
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
        const ImVec4 color = check.passed() ? ImVec4(0.4f, 1.0f, 0.4f, 1.0f) : ImVec4(1.0f, 0.4f, 0.4f, 1.0f);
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
    const ImVec4 color = worst <= 0.2f ? ImVec4(0.4f, 1.0f, 0.4f, 1.0f) : ImVec4(1.0f, 0.4f, 0.4f, 1.0f);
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
    if (resetButton("flow")) f = Params::Flow{};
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
        const ImVec4 color = check.passed() ? ImVec4(0.4f, 1.0f, 0.4f, 1.0f) : ImVec4(1.0f, 0.4f, 0.4f, 1.0f);
        ImGui::SameLine();
        ImGui::TextColored(color, "%s at t = %.2f s: max error %.2e m/s over %d points", check.passed() ? "PASS" : "FAIL",
                           check.time, check.maxError, check.points);
    }
}

void drawLanternPhysics(Params::LanternPhysics& p, Params::Lanterns& l, const sim::LanternStats& s) {
    if (resetButton("lanternPhysics")) p = Params::LanternPhysics{};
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
    const ImVec4 color = s.overlapPairs == 0 ? ImVec4(0.4f, 1.0f, 0.4f, 1.0f) : ImVec4(1.0f, 0.4f, 0.4f, 1.0f);
    ImGui::TextColored(color, "Overlapping pairs: %d (deepest %.1f mm)", s.overlapPairs, s.maxOverlap * 1000.0f);
    ImGui::Text("Worst since respawn: %.1f mm, in %lld steps", s.maxOverlapEver * 1000.0f, s.overlapStepsEver);
    ImGui::Text("Contact pair-steps resolved since respawn: %lld", s.contactsEver);
    ImGui::Text("By distance: <20 m %d, 20-80 m %d, >80 m %d", s.bands[0], s.bands[1], s.bands[2]);
    ImGui::Text("Mean drift along current: %.3f m/s", s.meanDriftAlong);
    ImGui::Text("Tilt: mean %.1f, max %.1f deg", s.meanTiltDeg, s.maxTiltDeg);
    ImGui::Text("Vertical speed rms %.3f m/s, |y - target| %.1f mm", s.rmsVelY, s.meanSurfaceGap * 1000.0f);
}

void drawLanternLook(Params::LanternLook& l) {
    if (resetButton("lanternLook")) l = Params::LanternLook{};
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
    ImGui::SliderFloat("Paper albedo", &l.paperAlbedo, 0.0f, 1.0f);
    ImGui::SliderFloat("Fibre", &l.fibre, 0.0f, 1.0f);
    ImGui::SliderFloat("Text chance", &l.textChance, 0.0f, 1.0f);
    ImGui::SeparatorText("Wood and light");
    hdrColor("Float color", l.floatColor);
    hdrColor("Frame color", l.frameColor);
    hdrColor("Candle wax", l.candleWaxColor);
    ImGui::SliderFloat("Ambient", &l.ambient, 0.0f, 3.0f);
    ImGui::SliderFloat("Sun diffuse", &l.sunDiffuse, 0.0f, 3.0f);
    ImGui::SliderFloat("Candle on wood", &l.candleOnWood, 0.0f, 3.0f);
}

void drawLod(Params::Lod& lod, const FrameStats& stats, const fx::LodStats& s) {
    if (resetButton("lod")) lod = Params::Lod{};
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
    if (resetButton("fire")) f = Params::Fire{};
    ImGui::Checkbox("Enabled", &f.enabled);
    ImGui::SliderFloat("Flame size", &f.flameSize, 0.25f, 2.0f);
    ImGui::SliderFloat("Spawn rate", &f.spawnRate, 0.0f, 200.0f, "%.0f /s x flicker (near)");
    ImGui::SliderFloat("Life min", &f.lifeMin, 0.05f, 2.0f, "%.2f s");
    ImGui::SliderFloat("Life max", &f.lifeMax, 0.05f, 2.0f, "%.2f s");
    ImGui::SliderFloat("Turbulence", &f.turbulence, 0.0f, 5.0f, "%.2f sizes/s^2");
    ImGui::SliderFloat("Buoyancy", &f.buoyancy, 0.0f, 6.0f, "%.2f sizes/s^2");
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
    ImGui::TextColored(inside ? ImVec4(0.4f, 1.0f, 0.4f, 1.0f) : ImVec4(1.0f, 0.4f, 0.4f, 1.0f),
                       "Sprite reach: %.2f of inner half-width, %.2f of paper top", fire.maxReachSide,
                       fire.maxReachTop);
}

void drawSmoke(Params::Smoke& s, const FrameStats& stats, const fx::SmokeStats& smoke) {
    if (resetButton("smoke")) s = Params::Smoke{};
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
    if (resetButton("flicker")) f = Params::Flicker{};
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
        char label[64];
        std::snprintf(label, sizeof(label), "nearest lantern (%.1f m), 2 s", fire.nearestDistance);
        ImGui::PlotLines("##flicker", fire.flickerHistory, n, offset, label, sim::Flicker::kMin, sim::Flicker::kMax,
                         ImVec2(-1.0f, 50.0f));
    }
}

void drawReflection(Params::Reflection& r, const FrameStats& stats, unsigned texture) {
    if (resetButton("reflection")) r = Params::Reflection{};
    ImGui::Checkbox("Enabled", &r.enabled);
    ImGui::SameLine();
    ImGui::Checkbox("Show texture", &r.showTexture);
    ImGui::SliderFloat("Resolution", &r.resolutionScale, 0.1f, 1.0f, "%.2f x framebuffer");
    ImGui::SliderFloat("Clip offset", &r.clipOffset, 0.0f, 1.0f, "%.2f m below y = 0");
    ImGui::SliderFloat("Distortion across", &r.distortH, 0.0f, 0.3f, "%.3f");
    ImGui::SliderFloat("Distortion vertical", &r.distortV, 0.0f, 0.6f, "%.3f");
    ImGui::SliderFloat("Blur across", &r.blurH, 0.0f, 8.0f, "%.1f texels");
    ImGui::SliderFloat("Blur vertical", &r.blurV, 0.0f, 8.0f, "%.1f texels");
    ImGui::SliderFloat("Strength", &r.strength, 0.0f, 6.0f);
    ImGui::SliderFloat("Min Fresnel", &r.minFresnel, 0.0f, 1.0f, "%.2f (reflected objects)");
    ImGui::Text("Target %dx%d, GPU %.3f ms", stats.reflectionW, stats.reflectionH, stats.reflectionGpuMs);
    if (r.enabled && r.showTexture && texture != 0 && stats.reflectionW > 0) {
        const float w = ImGui::GetContentRegionAvail().x;
        const float h = w * static_cast<float>(stats.reflectionH) / static_cast<float>(stats.reflectionW);
        // The mirrored camera's image is upside down relative to the scene; flip it back for viewing.
        ImGui::Image(static_cast<ImTextureID>(texture), ImVec2(w, h), ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f));
    }
}

void drawRipples(Params::Ripples& r, const sim::RippleStats& s, const sim::RippleShiftCheck& check,
                 unsigned preview, UiActions& actions) {
    if (resetButton("ripples")) r = Params::Ripples{};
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
        ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.2f, 1.0f),
                           "ω_max·dt %.3f > %.2f (ω_max %.1f /s); raise α or lower g", s.courant,
                           sim::RippleSim::kMaxOmegaDt, omega);
    } else {
        ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.4f, 1.0f), "ω_max·dt %.3f (ω_max %.1f /s, c_ref %.2f m/s)",
                           s.courant, omega, s.speed);
    }
    ImGui::Text("Field %.0f m / %d^2 (%.1f cm/texel)", sim::RippleSim::kFieldSize, sim::RippleSim::kResolution,
                sim::RippleSim::kCellSize * 100.0f);
    ImGui::Text("GPU %.3f ms, %d steps this frame, %lld ever; readback %.3f ms", s.gpuMs, s.steps, s.stepsEver,
                s.readbackMs);
    ImGui::Text("Lantern splats %d, mouse this frame %d (%lld ever), recenters %d", s.lanternSplats, s.mouseSplats,
                s.mouseSplatsEver, s.recenters);
    ImGui::Text("Readback max |h| %.4f m; readbacks %lld (skipped %lld)", s.maxAbs, s.readbacks, s.readbackSkips);
    if (ImGui::Button("Check re-center")) actions.runRippleCheck = true;
    if (check.valid) {
        const ImVec4 col = check.passed() ? ImVec4(0.4f, 0.9f, 0.4f, 1.0f) : ImVec4(1.0f, 0.35f, 0.35f, 1.0f);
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
    if (resetButton("lights")) l = Params::Lights{};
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

void DebugUI::draw(Params& params, const UiInputs& in, UiActions& actions) {
    const FrameStats& stats = in.stats;
    const gfx::Camera& camera = in.camera;
    const sim::LanternStats& lanterns = in.lanterns;
    ImGui::SetNextWindowPos(ImVec2(10.0f, 10.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(380.0f, 0.0f), ImGuiCond_FirstUseEver);
    ImGui::Begin("Lanterns");

    // --demo can force one section open (and close the others) so the swept slider stays visible
    // on a short 640×360 window where Performance would otherwise fill the panel.
    const int demoFocus = params.demoUiFocus;
    auto header = [demoFocus](const char* label, bool defaultOpen, int focusId) {
        if (demoFocus != 0) ImGui::SetNextItemOpen(demoFocus == focusId, ImGuiCond_Always);
        const ImGuiTreeNodeFlags flags =
            (demoFocus == 0 && defaultOpen) ? ImGuiTreeNodeFlags_DefaultOpen : ImGuiTreeNodeFlags_None;
        return ImGui::CollapsingHeader(label, flags);
    };

    if (header("Performance", true, 0)) {
        ImGui::Text("FPS: %.1f  (%.2f ms)", stats.fps, stats.frameMs);
        float maxMs = *std::max_element(stats.frameMsHistory.begin(), stats.frameMsHistory.end());
        ImGui::PlotLines("##frametime", stats.frameMsHistory.data(), FrameStats::kHistory, stats.historyOffset,
                         "frame time (ms)", 0.0f, std::max(maxMs, 20.0f), ImVec2(-1.0f, 50.0f));
        ImGui::Text("GPU: reflection %.3f, scene %.3f, post %.3f, ripples %.3f ms", stats.reflectionGpuMs,
                    stats.sceneGpuMs, stats.postGpuMs, stats.rippleGpuMs);
        ImGui::Text("Lantern lights: %d active", in.lights.active);
        ImGui::Text("Draw calls: %d (+ ImGui)", stats.drawCalls);
        ImGui::Text("Water grid: %d vertices, %d triangles", stats.waterVertices, stats.waterTriangles);
        ImGui::Text("Lanterns: %d simulated, %d drawn; flow arrows: %d", lanterns.count, stats.lanternInstances,
                    stats.flowArrows);
        ImGui::Text("LOD: near %d, mid %d, far %d", stats.lodNear, stats.lodMid, stats.lodFar);
        ImGui::Text("Particles: %d alive / %d (fire %d, smoke %d, glow %d drawn)", stats.particlesAlive,
                    stats.particleCapacity, stats.fireInstances, stats.smokeInstances, stats.farGlowInstances);
        ImGui::Text("Sim: %d steps, %.3f ms (lanterns %.3f ms/step)", stats.substeps, stats.simMs, lanterns.stepMs);
        ImGui::Text("Fire: %.3f ms/frame, smoke: %.3f ms, sprite upload %.3f ms", stats.fireMs, stats.smokeMs,
                    stats.particlePrepareMs);
        ImGui::Text("Sim time: %.2f s  (%lld steps)", stats.simTime, stats.totalSteps);
        ImGui::Text("Framebuffer %dx%d  (window %dx%d)", stats.framebufferW, stats.framebufferH, stats.windowW,
                    stats.windowH);
    }

    if (header("Scene", false, -1)) {
        if (resetButton("scene")) {
            params.scene = Params::Scene{};
            params.lanterns.count = Params::Lanterns{}.count;
            params.lanterns.seed = Params::Lanterns{}.seed;
        }
        ImGui::SliderInt("Lantern count", &params.lanterns.count, 20, 500);
        int lanternSeed = static_cast<int>(params.lanterns.seed);
        if (ImGui::InputInt("Lantern seed", &lanternSeed)) params.lanterns.seed = static_cast<unsigned>(std::max(lanternSeed, 0));
        ImGui::SameLine();
        if (ImGui::Button("Respawn all")) actions.respawnLanterns = true;
        ImGui::SliderFloat("Time scale", &params.scene.timeScale, 0.0f, 3.0f);
        ImGui::Checkbox("Paused (Space)", &params.scene.paused);
        ImGui::SliderFloat("Sun height", &params.scene.sunElevationDeg, -5.0f, 60.0f, "%.1f deg");
        ImGui::SliderFloat("Sun angle", &params.scene.sunAzimuthDeg, -180.0f, 180.0f, "%.1f deg");
    }

    if (header("Camera", false, -1)) {
        if (resetButton("camera")) params.camera = Params::Camera{};
        if (ImGui::Button("Reference shot (1)")) actions.referenceCamera = true;
        ImGui::SameLine();
        if (ImGui::Button("Orbit view")) actions.resetOrbitCamera = true;
        ImGui::SameLine();
        if (ImGui::Button("High view")) actions.highCamera = true;
        ImGui::SameLine();
        if (ImGui::Button("Follow lantern")) actions.followLantern = true;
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

    if (header("Waves", false, 3)) drawWaves(params.waves, in.waves, in.waveCheck, actions);
    if (header("Ripples", false, -1)) {
        drawRipples(params.ripples, in.ripples, in.rippleCheck, in.rippleTexture, actions);
    }
    if (header("Reflection", false, -1)) {
        drawReflection(params.reflection, stats, in.reflectionTexture);
    }
    if (header("Lantern lights", false, -1)) {
        drawLights(params.lights, in.lights);
    }
    if (header("LOD", true, -1)) {
        drawLod(params.lod, stats, in.lod);
    }
    if (header("Fire", true, 1)) {
        drawFire(params.fire, stats, in.fire);
    }
    if (header("Smoke", true, -1)) {
        drawSmoke(params.smoke, stats, in.smoke);
    }
    if (header("Flicker", false, -1)) {
        drawFlicker(params.flicker, lanterns, in.fire);
    }
    if (header("Flow", false, 2)) {
        drawFlow(params.flow, in.flow, lanterns, in.flowCheck, actions);
    }
    if (header("Lantern physics", false, -1)) {
        drawLanternPhysics(params.lanternPhysics, params.lanterns, lanterns);
    }
    if (header("Lantern look", false, -1)) drawLanternLook(params.lanternLook);
    if (header("Sky", false, -1)) drawSky(params.sky);
    if (header("Shoreline", false, -1)) drawShore(params.shore);

    if (header("Rendering", false, -1)) {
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
        ImGui::SliderFloat("Sun specular", &r.sunSpecIntensity, 0.0f, 50.0f);
        ImGui::SliderFloat("Specular power", &r.sunSpecPower, 10.0f, 5000.0f, "%.0f", ImGuiSliderFlags_Logarithmic);
        ImGui::SliderFloat("Sun glow", &r.sunGlowIntensity, 0.0f, 5.0f);
        ImGui::SliderFloat("Glow power", &r.sunGlowPower, 1.0f, 500.0f, "%.0f", ImGuiSliderFlags_Logarithmic);
        if (ImGui::TreeNode("Water roughness (ocean step 1)")) {
            ImGui::SliderFloat("Slope variance base", &r.slopeVarianceBase, 0.0f, 0.05f, "%.4f");
            ImGui::SliderFloat("Filtered-wave scale", &r.slopeVarianceScale, 0.0f, 4.0f);
            ImGui::SliderFloat("Distance variance", &r.slopeVarianceDistance, 0.0f, 0.0002f, "%.6f /m");
            ImGui::SliderFloat("Sky rough scale", &r.skyRoughScale, 0.0f, 40.0f);
            ImGui::SliderFloat("Reflection mip scale", &r.reflectionMipScale, 0.0f, 48.0f);
            ImGui::SliderFloat("Reflection aniso", &r.reflectionAniso, 0.0f, 8.0f);
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("Horizon fill (ocean step 3)")) {
            ImGui::Checkbox("Far water pass", &r.farWater);
            ImGui::SliderFloat("Mesh edge fade start", &r.meshEdgeFadeStart, 0.5f, 0.99f, "%.2f");
            ImGui::SliderFloat("Horizon fog strength", &r.horizonFogStrength, 0.0f, 1.0f);
            ImGui::SliderFloat("Horizon fog angle", &r.horizonFogAngleDeg, 0.5f, 12.0f, "%.1f deg");
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("Water lighting (ocean step 4)")) {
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
        ImGui::Checkbox("Wireframe water", &r.wireframeWater);
        ImGui::SameLine();
        ImGui::Checkbox("Show grid", &r.showGrid);
        ImGui::SameLine();
        ImGui::Checkbox("VSync", &r.vsync);
        if (ImGui::Button("Reload shaders (F5)")) actions.reloadShaders = true;
        ImGui::SameLine();
        if (ImGui::Button("Screenshot (F12)")) actions.saveScreenshot = true;
        if (!in.shaderStatus.empty()) ImGui::TextWrapped("%s", in.shaderStatus.c_str());
    }

    ImGui::End();
}
