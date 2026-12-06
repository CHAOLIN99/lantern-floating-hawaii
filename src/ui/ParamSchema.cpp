#include "ui/ParamSchema.h"

#include "render/LightManager.h"
#include "sim/Flicker.h"
#include "sim/WaveModel.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <unordered_map>

namespace ui {

namespace {

// Each row's field accessor only compiles if the field has the declared kind's C++ type.
template <ParamKind K> struct Field;
template <> struct Field<ParamKind::Float> { using T = float; };
template <> struct Field<ParamKind::Int> { using T = int; };
template <> struct Field<ParamKind::Bool> { using T = bool; };
template <> struct Field<ParamKind::Color> { using T = glm::vec3; };
template <> struct Field<ParamKind::Seed> { using T = unsigned; };

template <ParamKind K> void* typed(typename Field<K>::T* p) { return p; }

#define P(kind, section, group, label, path, lo, hi, format, log, web)                                            \
    ParamInfo {                                                                                                    \
        #path, ParamKind::kind, section, group, label, static_cast<double>(lo), static_cast<double>(hi), format, log, \
            web, [](Params& p) -> void* { return typed<ParamKind::kind>(&p.path); }                                \
    }

// Panel order. Ranges, labels and formats are the ones the ImGui panel used before this table
// existed. One range was corrected since: rendering.meshEdgeFadeStart, 0.5 → 0.35 (the clamp in
// water.frag).
const std::vector<ParamInfo> kParams = {
    P(Float, "scene", "", "Simulation speed", scene.timeScale, 0.0f, 3.0f, "%.2fx", false, true),
    P(Bool, "scene", "", "Paused", scene.paused, 0, 0, "", false, true),
    P(Int, "scene", "", "Lantern count", lanterns.count, 20, 500, "%d", false, true),
    P(Seed, "scene", "", "Seed", lanterns.seed, 0, kSeedMax, "%d", false, true),
    P(Float, "scene", "", "Sun height", scene.sunElevationDeg, -5.0f, 60.0f, "%.1f deg", false, true),
    P(Float, "scene", "", "Sun angle", scene.sunAzimuthDeg, -180.0f, 180.0f, "%.1f deg", false, true),
    P(Float, "camera", "", "FOV", camera.fovDeg, 20.0f, 100.0f, "%.0f deg", false, true),
    P(Float, "camera", "", "Fly speed", camera.flySpeed, 0.5f, 200.0f, "%.1f m/s", true, true),
    P(Float, "camera", "", "Look sensitivity", camera.lookSensitivity, 0.001f, 0.02f, "%.4f", false, true),
    P(Float, "waves", "", "Amplitude scale", waves.amplitudeScale, 0.0f, 3.0f, "%.3f", false, true),
    P(Float, "waves", "", "Wavelength scale", waves.wavelengthScale, 0.25f, 3.0f, "%.3f", false, true),
    P(Float, "waves", "", "Wind direction", waves.windDirDeg, -180.0f, 180.0f, "%.0f deg", false, true),
    P(Float, "waves", "", "Direction spread", waves.spreadDeg, 0.0f, 90.0f, "%.0f deg", false, true),
    P(Float, "waves", "", "Steepness Q", waves.steepness, 0.0f, 1.0f, "%.3f", false, true),
    P(Int, "waves", "", "Wave count", waves.count, 1, sim::WaveModel::kMaxWaves, "%d", false, true),
    P(Seed, "waves", "", "Seed", waves.seed, 0, kSeedMax, "%d", false, true),
    P(Float, "waves", "JONSWAP spectrum and fade", "Wind speed U10", waves.windSpeed, 2.0f, 20.0f, "%.1f m/s", false, true),
    P(Float, "waves", "JONSWAP spectrum and fade", "JONSWAP gamma", waves.jonswapGamma, 1.0f, 7.0f, "%.3f", false, true),
    P(Float, "waves", "JONSWAP spectrum and fade", "Spectrum scale", waves.spectrumScale, 0.0f, 3.0f, "%.3f", false, true),
    P(Float, "waves", "JONSWAP spectrum and fade", "Min wavelength", waves.minWavelength, 0.1f, 5.0f, "%.2f m", false, true),
    P(Float, "waves", "JONSWAP spectrum and fade", "Max wavelength", waves.maxWavelength, 1.0f, 60.0f, "%.1f m", false, true),
    P(Float, "waves", "JONSWAP spectrum and fade", "Min amplitude", waves.minAmplitude, 0.0f, 0.1f, "%.3f m", false, true),
    P(Float, "waves", "JONSWAP spectrum and fade", "Max amplitude", waves.maxAmplitude, 0.0f, 0.5f, "%.3f m", false, true),
    P(Float, "waves", "JONSWAP spectrum and fade", "Wavelength jitter", waves.wavelengthJitter, 0.0f, 0.4f, "%.3f", false, true),
    P(Float, "waves", "JONSWAP spectrum and fade", "Fade start", waves.fadeStartWavelengths, 2.0f, 60.0f, "%.0f wavelengths", false, true),
    P(Float, "waves", "JONSWAP spectrum and fade", "Fade end", waves.fadeEndWavelengths, 3.0f, 120.0f, "%.0f wavelengths", false, true),
    P(Bool, "waves", "Detail normals", "Enabled", waves.detailNormals, 0, 0, "", false, true),
    P(Float, "waves", "Detail normals", "Strength", waves.detailStrength, 0.0f, 1.5f, "%.3f", false, true),
    P(Float, "waves", "Detail normals", "Variance to sigma2", waves.detailVariance, 0.0f, 2.0f, "%.3f", false, true),
    P(Float, "waves", "Detail normals", "Fade start", waves.detailFadeStart, 5.0f, 120.0f, "%.0f m", false, true),
    P(Float, "waves", "Detail normals", "Fade end", waves.detailFadeEnd, 20.0f, 400.0f, "%.0f m", false, true),
    P(Float, "waves", "Detail normals", "Scale 0", waves.detailScale0, 0.05f, 2.0f, "%.3f /m", false, true),
    P(Float, "waves", "Detail normals", "Scale 1", waves.detailScale1, 0.0f, 4.0f, "%.3f /m", false, true),
    P(Float, "waves", "Detail normals", "Scale 2", waves.detailScale2, 0.0f, 8.0f, "%.3f /m", false, true),
    P(Float, "waves", "Detail normals", "Angle 0", waves.detailAngle0Deg, -180.0f, 180.0f, "%.0f deg", false, true),
    P(Float, "waves", "Detail normals", "Angle 1", waves.detailAngle1Deg, -180.0f, 180.0f, "%.0f deg", false, true),
    P(Float, "waves", "Detail normals", "Angle 2", waves.detailAngle2Deg, -180.0f, 180.0f, "%.0f deg", false, true),
    P(Bool, "waves", "CPU vs GPU check", "Markers", waves.showMarkers, 0, 0, "", false, false),
    P(Bool, "ripples", "", "Enabled", ripples.enabled, 0, 0, "", false, true),
    P(Bool, "ripples", "", "Feed lanterns", ripples.feedLanterns, 0, 0, "", false, true),
    P(Bool, "ripples", "", "Show texture", ripples.showTexture, 0, 0, "", false, false),
    P(Float, "ripples", "", "Gravity g", ripples.gravity, 1.0f, 20.0f, "%.2f m/s^2", false, true),
    P(Float, "ripples", "", "Velocity damping α", ripples.alpha, 0.0f, 3.0f, "%.2f /s", false, true),
    P(Float, "ripples", "", "Capillary length", ripples.capillaryLength, 0.0f, 0.2f, "%.3f m", false, true),
    P(Float, "ripples", "", "Lantern splat", ripples.lanternSplat, 0.0f, 2.0f, "%.2f", false, true),
    P(Float, "ripples", "", "Lantern splat radius", ripples.lanternSplatRadius, 0.05f, 2.0f, "%.2f x size", false, true),
    P(Float, "ripples", "", "Mouse splat radius", ripples.mouseSplatRadius, 0.05f, 1.0f, "%.2f m", false, true),
    P(Float, "ripples", "", "Mouse splat depth", ripples.mouseSplatDepth, 0.0f, 0.1f, "%.3f m", false, true),
    P(Int, "ripples", "", "Impulse steps", ripples.impulseSteps, 1, 4, "%d", false, true),
    P(Float, "ripples", "", "Ahead distance", ripples.aheadDistance, 0.0f, 20.0f, "%.1f m", false, true),
    P(Float, "ripples", "", "Re-center distance", ripples.recenterDistance, 1.0f, 12.0f, "%.1f m", false, true),
    P(Float, "ripples", "", "Fade width", ripples.fadeWidth, 0.0f, 8.0f, "%.1f m", false, true),
    P(Bool, "reflection", "", "Enabled", reflection.enabled, 0, 0, "", false, true),
    P(Bool, "reflection", "", "Show texture", reflection.showTexture, 0, 0, "", false, false),
    P(Float, "reflection", "", "Resolution", reflection.resolutionScale, 0.1f, 1.0f, "%.2f x framebuffer", false, true),
    P(Float, "reflection", "", "Clip offset", reflection.clipOffset, 0.0f, 1.0f, "%.2f m below y = 0", false, true),
    P(Float, "reflection", "", "Distortion across", reflection.distortH, 0.0f, 0.3f, "%.3f", false, true),
    P(Float, "reflection", "", "Distortion vertical", reflection.distortV, 0.0f, 0.4f, "%.3f", false, true),
    P(Float, "reflection", "", "Blur across", reflection.blurH, 0.0f, 8.0f, "%.1f texels", false, true),
    P(Float, "reflection", "", "Blur vertical", reflection.blurV, 0.0f, 8.0f, "%.1f texels", false, true),
    P(Float, "reflection", "", "Strength", reflection.strength, 0.0f, 8.0f, "%.3f", false, true),
    P(Float, "reflection", "", "Min Fresnel", reflection.minFresnel, 0.0f, 1.0f, "%.2f (reflected objects)", false, true),
    P(Float, "physics", "Buoyancy and tilt", "Buoyancy k", lanternPhysics.buoyancyK, 1.0f, 200.0f, "%.1f 1/s^2", true, true),
    P(Float, "physics", "Buoyancy and tilt", "Damping ratio", lanternPhysics.buoyancyDamping, 0.05f, 2.0f, "%.3f", false, true),
    P(Float, "physics", "Buoyancy and tilt", "Draft", lanternPhysics.draft, 0.0f, 1.0f, "%.2f of float", false, true),
    P(Float, "physics", "Buoyancy and tilt", "Tilt k", lanternPhysics.tiltK, 1.0f, 200.0f, "%.1f 1/s^2", true, true),
    P(Float, "physics", "Buoyancy and tilt", "Tilt damping", lanternPhysics.tiltDamping, 0.05f, 2.0f, "%.3f", false, true),
    P(Float, "physics", "Buoyancy and tilt", "Tilt limit", lanternPhysics.tiltLimitDeg, 0.0f, 45.0f, "%.1f deg", false, true),
    P(Float, "physics", "Buoyancy and tilt", "Tilt ref size", lanternPhysics.tiltRefSize, 0.05f, 1.0f, "%.2f m", false, true),
    P(Float, "physics", "Drift", "Drag", lanternPhysics.drag, 0.05f, 10.0f, "%.2f 1/s", true, true),
    P(Float, "physics", "Drift", "Wander speed", lanternPhysics.wanderSpeed, 0.0f, 0.3f, "%.3f m/s", false, true),
    P(Float, "physics", "Drift", "Wander frequency", lanternPhysics.wanderFrequency, 0.001f, 0.5f, "%.3f Hz", true, true),
    P(Float, "physics", "Drift", "Yaw spin", lanternPhysics.yawSpin, 0.0f, 3.0f, "%.2f x vorticity", false, true),
    P(Float, "physics", "Drift", "Yaw damping", lanternPhysics.yawDamping, 0.01f, 10.0f, "%.2f 1/s", true, true),
    P(Bool, "physics", "Collisions", "Collisions", lanternPhysics.collisions, 0, 0, "", false, true),
    P(Bool, "physics", "Collisions", "Show circles", lanternPhysics.showCollisionCircles, 0, 0, "", false, true),
    P(Int, "physics", "Collisions", "Iterations", lanternPhysics.collisionIterations, 1, 8, "%d", false, true),
    P(Float, "physics", "Collisions", "Radius", lanternPhysics.collisionRadius, 0.3f, 1.5f, "%.2f x size", false, true),
    P(Float, "physics", "Collisions", "Restitution", lanternPhysics.restitution, 0.0f, 1.0f, "%.3f", false, true),
    P(Float, "spawning", "Spawning and recycling", "Min size", lanterns.minSize, 0.1f, 1.0f, "%.2f m", false, true),
    P(Float, "spawning", "Spawning and recycling", "Max size", lanterns.maxSize, 0.1f, 1.0f, "%.2f m", false, true),
    P(Float, "spawning", "Spawning and recycling", "Far size scale", lanterns.farSizeScale, 0.3f, 1.0f, "%.3f", false, true),
    P(Float, "spawning", "Spawning and recycling", "Strip length", lanterns.stripLength, 50.0f, 1000.0f, "%.0f m", false, true),
    P(Float, "spawning", "Spawning and recycling", "Strip width", lanterns.stripWidth, 20.0f, 400.0f, "%.0f m", false, true),
    P(Float, "spawning", "Spawning and recycling", "Strip back", lanterns.stripBack, 0.0f, 50.0f, "%.0f m", false, true),
    P(Float, "spawning", "Spawning and recycling", "Spawn near", lanterns.spawnNear, 0.5f, 30.0f, "%.1f m", false, true),
    P(Float, "spawning", "Spawning and recycling", "Spawn falloff", lanterns.spawnFalloff, 0.0f, 2.0f, "%.3f", false, true),
    P(Float, "spawning", "Spawning and recycling", "Entry depth", lanterns.entryDepth, 0.0f, 10.0f, "%.1f m", false, true),
    P(Float, "spawning", "Spawning and recycling", "Wedge half-width", lanterns.spawnWedgeHalfWidth, 0.0f, 30.0f, "%.1f m", false, true),
    P(Float, "spawning", "Spawning and recycling", "Wedge slope", lanterns.spawnWedgeSlope, 0.0f, 3.0f, "%.3f", false, true),
    P(Float, "spawning", "Spawning and recycling", "Min life", lanterns.minLife, 1.0f, 120.0f, "%.0f s", false, true),
    P(Float, "spawning", "Spawning and recycling", "Mean life", lanterns.meanLife, 5.0f, 1200.0f, "%.0f s", true, true),
    P(Float, "spawning", "Spawning and recycling", "Fade time", lanterns.fadeTime, 0.05f, 5.0f, "%.2f s", false, true),
    P(Float, "flow", "", "Drift speed", flow.driftSpeed, 0.0f, 1.0f, "%.3f m/s", false, true),
    P(Float, "flow", "", "Drift direction", flow.driftDirDeg, -180.0f, 180.0f, "%.0f deg", false, true),
    P(Float, "flow", "", "Curl strength", flow.curlStrength, 0.0f, 1.0f, "%.3f m/s rms", false, true),
    P(Float, "flow", "", "Curl frequency", flow.curlFrequency, 0.005f, 0.5f, "%.3f 1/m", true, true),
    P(Float, "flow", "", "Curl time scale", flow.curlTimeScale, 0.0f, 0.5f, "%.3f", false, true),
    P(Seed, "flow", "", "Curl seed", flow.curlSeed, 0, kSeedMax, "%d", false, true),
    P(Float, "flow", "", "Stokes multiplier", flow.stokesMultiplier, 0.0f, 5.0f, "%.3f", false, true),
    P(Bool, "flow", "", "Show flow arrows", flow.showArrows, 0, 0, "", false, true),
    P(Bool, "flow", "", "Show lantern trails", flow.showTrails, 0, 0, "", false, true),
    P(Float, "flow", "Arrow grid", "Spacing", flow.arrowSpacing, 0.5f, 10.0f, "%.1f m", false, true),
    P(Float, "flow", "Arrow grid", "Extent", flow.arrowExtent, 5.0f, 200.0f, "%.0f m", false, true),
    P(Float, "flow", "Arrow grid", "Length", flow.arrowSeconds, 0.5f, 30.0f, "%.1f s x speed", false, true),
    P(Float, "flow", "Arrow grid", "Fade distance", flow.arrowFadeDistance, 10.0f, 400.0f, "%.0f m", false, true),
    P(Float, "flow", "Trails", "Trail length", flow.trailSeconds, 2.0f, 120.0f, "%.0f s", false, true),
    P(Float, "flow", "Trails", "Point interval", flow.trailInterval, 0.1f, 2.0f, "%.2f s", false, true),
    P(Color, "look", "Paper", "Cream tint", lanternLook.paperCream, 0, 0, "", false, true),
    P(Color, "look", "Paper", "Orange tint", lanternLook.paperOrange, 0, 0, "", false, true),
    P(Color, "look", "Paper", "Candle color", lanternLook.candleColor, 0, 0, "", false, true),
    P(Float, "look", "Paper", "Glow", lanternLook.glow, 0.0f, 30.0f, "%.2f", true, true),
    P(Float, "look", "Paper", "Glow radius", lanternLook.glowRadius, 0.1f, 2.0f, "%.2f x size", false, true),
    P(Float, "look", "Paper", "Glow variation", lanternLook.glowVariation, 0.0f, 0.5f, "%.3f", false, true),
    P(Float, "look", "Paper", "Paper alpha", lanternLook.paperAlpha, 0.0f, 1.0f, "%.3f", false, true),
    P(Float, "look", "Paper", "Paper alpha near flame", lanternLook.paperAlphaNearFlame, 0.0f, 1.0f, "%.3f", false, true),
    P(Float, "look", "Paper", "Flame window", lanternLook.flameWindow, 0.05f, 1.0f, "%.2f x size", false, true),
    P(Float, "look", "Paper", "Flame spot boost", lanternLook.flameSpotBoost, 0.0f, 6.0f, "%.3f", false, true),
    P(Float, "look", "Paper", "Flame bloom", lanternLook.flameBloom, 0.0f, 3.0f, "%.3f", false, true),
    P(Float, "look", "Paper", "Paper albedo", lanternLook.paperAlbedo, 0.0f, 1.0f, "%.3f", false, true),
    P(Float, "look", "Paper", "Fibre", lanternLook.fibre, 0.0f, 1.0f, "%.3f", false, true),
    P(Color, "look", "Wood and light", "Float color", lanternLook.floatColor, 0, 0, "", false, true),
    P(Float, "look", "Wood and light", "Wood grain", lanternLook.woodGrain, 0.0f, 1.0f, "%.3f", false, true),
    P(Float, "look", "Wood and light", "Wet darkening", lanternLook.wetDarkening, 0.0f, 1.0f, "%.3f", false, true),
    P(Color, "look", "Wood and light", "Frame color", lanternLook.frameColor, 0, 0, "", false, true),
    P(Color, "look", "Wood and light", "Cord color", lanternLook.cordColor, 0, 0, "", false, true),
    P(Color, "look", "Wood and light", "Blossom color", lanternLook.blossomColor, 0, 0, "", false, true),
    P(Color, "look", "Wood and light", "Leaf color", lanternLook.leafColor, 0, 0, "", false, true),
    P(Color, "look", "Wood and light", "Candle wax", lanternLook.candleWaxColor, 0, 0, "", false, true),
    P(Float, "look", "Wood and light", "Ambient", lanternLook.ambient, 0.0f, 3.0f, "%.3f", false, true),
    P(Float, "look", "Wood and light", "Sun diffuse", lanternLook.sunDiffuse, 0.0f, 3.0f, "%.3f", false, true),
    P(Float, "look", "Wood and light", "Candle on wood", lanternLook.candleOnWood, 0.0f, 3.0f, "%.3f", false, true),
    P(Int, "lights", "", "Active lights", lights.count, 0, render::LightBlock::kMaxLights, "%d", false, true),
    P(Float, "lights", "", "Radius", lights.radius, 0.5f, 12.0f, "%.1f m", false, true),
    P(Float, "lights", "", "Selection band", lights.selectBand, 0.1f, 10.0f, "%.1f m", false, true),
    P(Float, "lights", "", "Intensity", lights.intensity, 0.0f, 5.0f, "%.3f", true, true),
    P(Color, "lights", "", "Light color", lights.color, 0, 0, "", false, true),
    P(Float, "lights", "", "Height", lights.height, 0.0f, 1.2f, "%.2f x size", false, true),
    P(Float, "lights", "", "Core radius", lights.coreRadius, 0.01f, 1.0f, "%.2f m", false, true),
    P(Float, "lights", "", "Water specular", lights.waterSpecular, 0.0f, 5.0f, "%.3f", false, true),
    P(Float, "lights", "", "Water shininess", lights.waterShininess, 10.0f, 4000.0f, "%.0f", true, true),
    P(Float, "lights", "", "On lanterns", lights.onLanterns, 0.0f, 5.0f, "%.3f", false, true),
    P(Bool, "fire", "", "Enabled", fire.enabled, 0, 0, "", false, true),
    P(Float, "fire", "", "Flame size", fire.flameSize, 0.25f, 2.0f, "%.3f", false, true),
    P(Float, "fire", "", "Spawn rate", fire.spawnRate, 0.0f, 200.0f, "%.0f /s x flicker (near)", false, true),
    P(Float, "fire", "", "Life min", fire.lifeMin, 0.05f, 2.0f, "%.2f s", false, true),
    P(Float, "fire", "", "Life max", fire.lifeMax, 0.05f, 2.0f, "%.2f s", false, true),
    P(Float, "fire", "", "Turbulence", fire.turbulence, 0.0f, 5.0f, "%.2f sizes/s^2", false, true),
    P(Float, "fire", "", "Buoyancy", fire.buoyancy, 0.0f, 6.0f, "%.2f sizes/s^2", false, true),
    P(Float, "fire", "", "Halo size", fire.haloSize, 0.0f, 1.5f, "%.2f x size", false, true),
    P(Float, "fire", "", "Halo intensity", fire.haloIntensity, 0.0f, 3.0f, "%.3f", false, true),
    P(Int, "fire", "", "Particle cap", fire.capacity, 1000, 100000, "%d", false, true),
    P(Float, "fire", "Motion", "Rise speed min", fire.upSpeedMin, 0.0f, 2.0f, "%.2f sizes/s", false, true),
    P(Float, "fire", "Motion", "Rise speed max", fire.upSpeedMax, 0.0f, 2.0f, "%.2f sizes/s", false, true),
    P(Float, "fire", "Motion", "Side speed", fire.sideSpeed, 0.0f, 0.5f, "%.3f sizes/s", false, true),
    P(Float, "fire", "Motion", "Wick radius", fire.wickRadius, 0.0f, 0.1f, "%.3f sizes", false, true),
    P(Float, "fire", "Motion", "Turbulence frequency", fire.turbulenceFrequency, 0.5f, 40.0f, "%.1f /size", false, true),
    P(Float, "fire", "Motion", "Turbulence speed", fire.turbulenceSpeed, 0.0f, 20.0f, "%.1f cells/s", false, true),
    P(Float, "fire", "Motion", "Center pull", fire.centerPull, 0.0f, 200.0f, "%.0f 1/s^2", false, true),
    P(Float, "fire", "Motion", "Side drag", fire.sideDrag, 0.0f, 20.0f, "%.1f 1/s", false, true),
    P(Float, "fire", "Motion", "Sprite size", fire.spriteSize, 0.01f, 0.35f, "%.3f sizes", false, true),
    P(Float, "fire", "Motion", "Growth", fire.growth, 1.0f, 3.0f, "%.2f x at mid-life", false, true),
    P(Float, "fire", "Motion", "Top fraction", fire.topFraction, 0.3f, 1.0f, "%.2f of inner height", false, true),
    P(Float, "fire", "Motion", "Top age rate", fire.topAgeRate, 1.0f, 10.0f, "%.3f", false, true),
    P(Float, "fire", "Motion", "Containment core", fire.containmentCore, 0.0f, 0.5f, "%.2f x diameter", false, true),
    P(Color, "fire", "Color over life", "Life 0", fire.color0, 0, 0, "", false, true),
    P(Color, "fire", "Color over life", "Stop 1", fire.color1, 0, 0, "", false, true),
    P(Color, "fire", "Color over life", "Stop 2", fire.color2, 0, 0, "", false, true),
    P(Color, "fire", "Color over life", "Life 1", fire.color3, 0, 0, "", false, true),
    P(Float, "fire", "Color over life", "Stop 1 at", fire.stop1, 0.01f, 0.98f, "%.2f of life", false, true),
    P(Float, "fire", "Color over life", "Stop 2 at", fire.stop2, 0.02f, 0.99f, "%.2f of life", false, true),
    P(Float, "fire", "Color over life", "Intensity", fire.intensity, 0.0f, 8.0f, "%.3f", true, true),
    P(Float, "fire", "Color over life", "Stretch", fire.stretch, 1.0f, 3.0f, "%.2f x tall", false, true),
    P(Float, "fire", "Color over life", "Soft distance", fire.softDistance, 0.0f, 0.2f, "%.3f m", false, true),
    P(Float, "fire", "Color over life", "Min sprite size", fire.minPixels, 0.0f, 4.0f, "%.1f px @720p", false, true),
    P(Bool, "smoke", "", "Enabled", smoke.enabled, 0, 0, "", false, true),
    P(Float, "smoke", "", "Spawn rate", smoke.spawnRate, 0.0f, 20.0f, "%.1f /s x (1.3-f)", false, true),
    P(Float, "smoke", "", "Life min", smoke.lifeMin, 0.5f, 8.0f, "%.2f s", false, true),
    P(Float, "smoke", "", "Life max", smoke.lifeMax, 0.5f, 8.0f, "%.2f s", false, true),
    P(Float, "smoke", "", "Rise speed", smoke.riseSpeed, 0.0f, 1.0f, "%.2f m/s", false, true),
    P(Float, "smoke", "", "Drag", smoke.drag, 0.0f, 5.0f, "%.2f 1/s", false, true),
    P(Float, "smoke", "", "Wind strength", smoke.windStrength, 0.0f, 3.0f, "%.3f", false, true),
    P(Float, "smoke", "", "Turbulence", smoke.turbulence, 0.0f, 2.0f, "%.2f m/s^2", false, true),
    P(Float, "smoke", "", "Size at birth", smoke.size0, 0.01f, 0.3f, "%.3f m", false, true),
    P(Float, "smoke", "", "Size at end", smoke.size1, 0.05f, 1.0f, "%.3f m", false, true),
    P(Float, "smoke", "", "Max alpha", smoke.maxAlpha, 0.0f, 0.4f, "%.3f", false, true),
    P(Color, "smoke", "", "Color", smoke.color, 0, 0, "", false, true),
    P(Float, "smoke", "Motion detail", "Turbulence frequency", smoke.turbulenceFrequency, 0.05f, 2.0f, "%.2f /m", false, true),
    P(Float, "smoke", "Motion detail", "Turbulence speed", smoke.turbulenceSpeed, 0.0f, 1.0f, "%.2f cells/s", false, true),
    P(Float, "smoke", "Motion detail", "Stretch", smoke.stretch, 1.0f, 2.0f, "%.3f", false, true),
    P(Float, "smoke", "Motion detail", "Soft distance", smoke.softDistance, 0.0f, 0.3f, "%.3f m", false, true),
    P(Float, "smoke", "Motion detail", "Min sprite size", smoke.minPixels, 0.0f, 4.0f, "%.1f px @720p", false, true),
    P(Float, "flicker", "", "Base", flicker.base, sim::Flicker::kMin, sim::Flicker::kMax, "%.3f", false, true),
    P(Float, "flicker", "", "Amplitude", flicker.amplitude, 0.0f, 3.0f, "%.3f", false, true),
    P(Float, "flicker", "", "Speed", flicker.speed, 0.0f, 5.0f, "%.3f", false, true),
    P(Float, "flicker", "", "Gust interval min", flicker.gustIntervalMin, 0.5f, 60.0f, "%.1f s", false, true),
    P(Float, "flicker", "", "Gust interval max", flicker.gustIntervalMax, 0.5f, 120.0f, "%.1f s", false, true),
    P(Float, "flicker", "", "Gust duration", flicker.gustDuration, 0.05f, 2.0f, "%.2f s", false, true),
    P(Float, "flicker", "", "Gust depth", flicker.gustDepth, 0.0f, 0.6f, "%.3f", false, true),
    P(Float, "flicker", "", "Glow smoothing", flicker.glowSmoothing, 0.0f, 0.5f, "%.3f s", false, true),
    P(Int, "lod", "", "Near count", lod.nearCount, 0, 200, "%d", false, true),
    P(Int, "lod", "", "Mid count", lod.midCount, 0, 300, "%d", false, true),
    P(Float, "lod", "", "Blend time", lod.blendTime, 0.05f, 2.0f, "%.2f s", false, true),
    P(Float, "lod", "", "Mid spawn rate", lod.midSpawnRate, 0.0f, 60.0f, "%.0f /s x flicker", false, true),
    P(Float, "lod", "", "Mid sprite scale", lod.midSpriteScale, 1.0f, 3.0f, "%.2f x", false, true),
    P(Float, "lod", "Far glow billboard", "Size", lod.farGlowSize, 0.05f, 1.0f, "%.2f x lantern", false, true),
    P(Float, "lod", "Far glow billboard", "Intensity", lod.farGlowIntensity, 0.0f, 8.0f, "%.3f", false, true),
    P(Color, "lod", "Far glow billboard", "Color", lod.farGlowColor, 0, 0, "", false, true),
    P(Color, "sky", "Gradient", "Horizon", sky.horizonColor, 0, 0, "", false, true),
    P(Color, "sky", "Gradient", "Mid", sky.midColor, 0, 0, "", false, true),
    P(Color, "sky", "Gradient", "Top", sky.topColor, 0, 0, "", false, true),
    P(Float, "sky", "Gradient", "Mid elevation", sky.midElevationDeg, 1.0f, 30.0f, "%.1f deg", false, true),
    P(Float, "sky", "Gradient", "Top elevation", sky.topElevationDeg, 5.0f, 90.0f, "%.1f deg", false, true),
    P(Float, "sky", "Gradient", "Anti-sun horizon", sky.antiSunHorizon, 0.0f, 1.0f, "%.3f", false, true),
    P(Color, "sky", "Sun", "Sun color", sky.sunColor, 0, 0, "", false, true),
    P(Float, "sky", "Sun", "Disc intensity", sky.sunDiscIntensity, 0.0f, 200.0f, "%.1f", true, true),
    P(Float, "sky", "Sun", "Disc radius", sky.sunDiscRadiusDeg, 0.1f, 3.0f, "%.2f deg", false, true),
    P(Float, "sky", "Sun", "Halo intensity", sky.haloIntensity, 0.0f, 10.0f, "%.3f", false, true),
    P(Float, "sky", "Sun", "Halo power", sky.haloPower, 10.0f, 2000.0f, "%.0f", true, true),
    P(Float, "sky", "Sun", "Glow intensity", sky.glowIntensity, 0.0f, 5.0f, "%.3f", false, true),
    P(Float, "sky", "Sun", "Glow power", sky.glowPower, 1.0f, 100.0f, "%.1f", true, true),
    P(Float, "sky", "Clouds", "Band low", sky.cloudLowDeg, 0.0f, 20.0f, "%.1f deg", false, true),
    P(Float, "sky", "Clouds", "Band high", sky.cloudHighDeg, 1.0f, 60.0f, "%.1f deg", false, true),
    P(Float, "sky", "Clouds", "Lower fade", sky.cloudLowFadeDeg, 0.1f, 10.0f, "%.1f deg", false, true),
    P(Float, "sky", "Clouds", "Upper fade", sky.cloudHighFadeDeg, 0.1f, 40.0f, "%.1f deg", false, true),
    P(Float, "sky", "Clouds", "Coverage", sky.cloudCoverage, 0.0f, 1.0f, "%.3f", false, true),
    P(Float, "sky", "Clouds", "Softness", sky.cloudSoftness, 0.01f, 1.0f, "%.3f", false, true),
    P(Float, "sky", "Clouds", "Scale", sky.cloudScale, 0.05f, 5.0f, "%.2f", true, true),
    P(Float, "sky", "Clouds", "Curvature", sky.cloudCurvature, 0.01f, 0.5f, "%.3f", false, true),
    P(Float, "sky", "Clouds", "Drift speed", sky.cloudSpeed, 0.0f, 0.05f, "%.4f", false, true),
    P(Color, "sky", "Clouds", "Underside", sky.cloudColor, 0, 0, "", false, true),
    P(Float, "sky", "Clouds", "Edge glow", sky.cloudEdgeGlow, 0.0f, 10.0f, "%.3f", false, true),
    P(Float, "sky", "Clouds", "Under glow", sky.cloudUnderGlow, 0.0f, 3.0f, "%.3f", false, true),
    P(Seed, "shore", "Layout (rebuilds mesh)", "Seed", shore.seed, 0, kSeedMax, "%d", false, true),
    P(Float, "shore", "Layout (rebuilds mesh)", "Start azimuth", shore.startAzimuthDeg, -90.0f, 90.0f, "%.1f deg", false, true),
    P(Float, "shore", "Layout (rebuilds mesh)", "End azimuth", shore.endAzimuthDeg, -90.0f, 120.0f, "%.1f deg", false, true),
    P(Float, "shore", "Layout (rebuilds mesh)", "Start distance", shore.startDistance, 200.0f, 3000.0f, "%.0f m", false, true),
    P(Float, "shore", "Layout (rebuilds mesh)", "End distance", shore.endDistance, 200.0f, 3000.0f, "%.0f m", false, true),
    P(Float, "shore", "Layout (rebuilds mesh)", "Max height", shore.maxHeightDeg, 0.2f, 10.0f, "%.2f deg", false, true),
    P(Int, "shore", "Layout (rebuilds mesh)", "City lights", shore.lightCount, 0, 400, "%d", false, true),
    P(Color, "shore", "Look", "Base color", shore.baseColor, 0, 0, "", false, true),
    P(Color, "shore", "Look", "Crest color", shore.crestColor, 0, 0, "", false, true),
    P(Float, "shore", "Look", "Haze", shore.haze, 0.0f, 1.0f, "%.3f", false, true),
    P(Color, "shore", "Look", "Light color", shore.lightColor, 0, 0, "", false, true),
    P(Float, "shore", "Look", "Light intensity", shore.lightIntensity, 0.0f, 50.0f, "%.3f", false, true),
    P(Float, "shore", "Look", "Light size", shore.lightSizePx, 1.0f, 10.0f, "%.1f px", false, true),
    P(Float, "shore", "Look", "Flicker", shore.lightFlicker, 0.0f, 1.0f, "%.3f", false, true),
    P(Float, "shore", "Look", "Flicker speed", shore.lightFlickerSpeed, 0.0f, 10.0f, "%.3f", false, true),
    P(Float, "rendering", "Tone and bloom", "Exposure", rendering.exposure, 0.05f, 8.0f, "%.2f", true, true),
    P(Float, "rendering", "Tone and bloom", "Bloom strength", rendering.bloomStrength, 0.0f, 3.0f, "%.3f", false, true),
    P(Float, "rendering", "Tone and bloom", "Bloom threshold", rendering.bloomThreshold, 0.0f, 5.0f, "%.3f", false, true),
    P(Float, "rendering", "Tone and bloom", "Bloom knee", rendering.bloomKnee, 0.0f, 2.0f, "%.3f", false, true),
    P(Float, "rendering", "Tone and bloom", "Bloom radius", rendering.bloomRadius, 0.5f, 3.0f, "%.3f", false, true),
    P(Float, "rendering", "Tone and bloom", "Vignette", rendering.vignette, 0.0f, 1.0f, "%.3f", false, true),
    P(Float, "rendering", "Tone and bloom", "Fog density", rendering.fogDensity, 0.0f, 0.003f, "%.5f /m", false, true),
    P(Color, "rendering", "Water shading", "Deep water", rendering.waterDeepColor, 0, 0, "", false, true),
    P(Float, "rendering", "Water shading", "Fresnel F0", rendering.fresnelF0, 0.0f, 0.2f, "%.3f", false, true),
    P(Float, "rendering", "Water shading", "Sun in reflection", rendering.reflectionSunScale, 0.0f, 1.0f, "%.3f", false, true),
    P(Float, "rendering", "Water shading", "Sun specular", rendering.sunSpecIntensity, 0.0f, 50.0f, "%.3f", false, true),
    P(Float, "rendering", "Water shading", "Sun glow", rendering.sunGlowIntensity, 0.0f, 5.0f, "%.3f", false, true),
    P(Float, "rendering", "Water roughness", "Slope variance base", rendering.slopeVarianceBase, 0.0f, 0.05f, "%.4f", false, true),
    P(Float, "rendering", "Water roughness", "Filtered-wave scale", rendering.slopeVarianceScale, 0.0f, 4.0f, "%.3f", false, true),
    P(Float, "rendering", "Water roughness", "Distance variance", rendering.slopeVarianceDistance, 0.0f, 0.0002f, "%.6f /m", false, true),
    P(Float, "rendering", "Water roughness", "Sky rough scale", rendering.skyRoughScale, 0.0f, 40.0f, "%.3f", false, true),
    P(Float, "rendering", "Water roughness", "Reflection mip scale", rendering.reflectionMipScale, 0.0f, 48.0f, "%.3f", false, true),
    P(Float, "rendering", "Water roughness", "Reflection aniso", rendering.reflectionAniso, 0.0f, 8.0f, "%.3f", false, true),
    P(Bool, "rendering", "Horizon fill", "Far water pass", rendering.farWater, 0, 0, "", false, true),
    P(Float, "rendering", "Horizon fill", "Mesh edge fade start", rendering.meshEdgeFadeStart, 0.35f, 0.99f, "%.2f", false, true), // the clamp in water.frag
    P(Float, "rendering", "Horizon fill", "Horizon fog strength", rendering.horizonFogStrength, 0.0f, 1.0f, "%.3f", false, true),
    P(Float, "rendering", "Horizon fill", "Horizon fog angle", rendering.horizonFogAngleDeg, 0.5f, 12.0f, "%.1f deg", false, true),
    P(Color, "rendering", "Water lighting", "Crest SSS color", rendering.waterSssColor, 0, 0, "", false, true),
    P(Float, "rendering", "Water lighting", "SSS strength", rendering.waterSssStrength, 0.0f, 2.0f, "%.3f", false, true),
    P(Float, "rendering", "Water lighting", "SSS backlit power", rendering.waterSssPower, 0.5f, 8.0f, "%.3f", false, true),
    P(Float, "rendering", "Water lighting", "SSS crest power", rendering.waterSssCrestPower, 0.5f, 6.0f, "%.3f", false, true),
    P(Color, "rendering", "Water lighting", "Deep nadir color", rendering.waterDeepNadirColor, 0, 0, "", false, true),
    P(Float, "rendering", "Water lighting", "Nadir mix", rendering.waterDeepNadirStrength, 0.0f, 1.0f, "%.3f", false, true),
    P(Float, "rendering", "Water lighting", "Nadir power", rendering.waterDeepNadirPower, 0.5f, 4.0f, "%.3f", false, true),
    P(Float, "rendering", "Water lighting", "Nadir fade", rendering.waterDeepNadirFadeM, 10.0f, 300.0f, "%.0f m", false, true),
    P(Float, "rendering", "Water lighting", "Specular AA scale", rendering.specularAaScale, 0.0f, 4.0f, "%.3f", false, true),
    P(Float, "rendering", "Water lighting", "Specular AA clamp", rendering.specularAaClamp, 0.0f, 0.2f, "%.3f", false, true),
    P(Float, "rendering", "Water grid (rebuilds mesh)", "Cell size", rendering.waterCellSize, 0.05f, 2.0f, "%.3f m", true, true),
    P(Int, "rendering", "Water grid (rebuilds mesh)", "Inner cells", rendering.waterInnerCells, 16, 1024, "%d", false, true),
    P(Float, "rendering", "Water grid (rebuilds mesh)", "Ring stretch", rendering.waterRingStretch, 0.5f, 8.0f, "%.3f", false, true),
    P(Float, "rendering", "Water grid (rebuilds mesh)", "Half-size", rendering.waterHalfSize, 100.0f, 5000.0f, "%.0f m", false, true),
    P(Bool, "rendering", "Debug", "Wireframe water", rendering.wireframeWater, 0, 0, "", false, true),
    P(Bool, "rendering", "Debug", "Show grid", rendering.showGrid, 0, 0, "", false, true),
    P(Bool, "rendering", "Debug", "VSync", rendering.vsync, 0, 0, "", false, false),
};

#undef P

const std::vector<ParamSection> kSections = {
    {"scene", "Overview", "Scene", true},
    {"camera", "Overview", "Camera", true},
    {"waves", "Water", "Waves", true},
    {"ripples", "Water", "Ripples", false},
    {"reflection", "Water", "Reflection", false},
    {"physics", "Lanterns", "Physics", true},
    {"spawning", "Lanterns", "Spawning and recycling", false},
    {"flow", "Lanterns", "Flow", false},
    {"look", "Lanterns", "Look", false},
    {"lights", "Lanterns", "Lights", false},
    {"fire", "Fire", "Fire", true},
    {"smoke", "Fire", "Smoke", false},
    {"flicker", "Fire", "Flicker", false},
    {"lod", "Fire", "Level of detail", false},
    {"sky", "Sky", "Sky", true},
    {"shore", "Sky", "Shoreline", false},
    {"rendering", "Render", "Rendering", true},
};

std::ptrdiff_t offsetIn(const Params& params, const void* address) {
    return static_cast<const char*>(address) - reinterpret_cast<const char*>(&params);
}

// Field offset -> entry, built once from a scratch Params.
const std::unordered_map<std::ptrdiff_t, const ParamInfo*>& byOffset() {
    static const auto map = [] {
        std::unordered_map<std::ptrdiff_t, const ParamInfo*> m;
        Params scratch;
        for (const ParamInfo& info : kParams) m[offsetIn(scratch, info.field(scratch))] = &info;
        return m;
    }();
    return map;
}

const std::unordered_map<std::string, const ParamInfo*>& byId() {
    static const auto map = [] {
        std::unordered_map<std::string, const ParamInfo*> m;
        for (const ParamInfo& info : kParams) m[info.id] = &info;
        return m;
    }();
    return map;
}

// The rules each panel section keeps after an edit (see keep*Ordered).
void keepOrdered(Params& p) {
    keepFireOrdered(p.fire);
    keepSmokeOrdered(p.smoke);
    keepFlickerOrdered(p.flicker);
}

void appendEscaped(std::string& out, const char* s) {
    out += '"';
    for (const char* c = s; *c; ++c) {
        if (*c == '"' || *c == '\\') {
            out += '\\';
            out += *c;
        } else if (static_cast<unsigned char>(*c) < 0x20) {
            char buf[8];
            std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned char>(*c));
            out += buf;
        } else {
            out += *c;
        }
    }
    out += '"';
}

// %.9g round-trips a float; whole numbers (ints, seeds, limits such as kSeedMax) are written exactly.
void appendNumber(std::string& out, double v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), v == std::floor(v) && std::fabs(v) < 1e15 ? "%.0f" : "%.9g", v);
    out += buf;
}

void appendValue(std::string& out, const ParamInfo& info, Params& params) {
    void* f = info.field(params);
    switch (info.kind) {
    case ParamKind::Float: appendNumber(out, *static_cast<float*>(f)); break;
    case ParamKind::Int: appendNumber(out, *static_cast<int*>(f)); break;
    case ParamKind::Seed: appendNumber(out, *static_cast<unsigned*>(f)); break;
    case ParamKind::Bool: out += *static_cast<bool*>(f) ? "true" : "false"; break;
    case ParamKind::Color: {
        const glm::vec3& c = *static_cast<glm::vec3*>(f);
        out += '[';
        appendNumber(out, c.r);
        out += ',';
        appendNumber(out, c.g);
        out += ',';
        appendNumber(out, c.b);
        out += ']';
        break;
    }
    }
}

const char* kindName(ParamKind k) {
    switch (k) {
    case ParamKind::Float: return "float";
    case ParamKind::Int: return "int";
    case ParamKind::Bool: return "bool";
    case ParamKind::Color: return "color";
    case ParamKind::Seed: return "seed";
    }
    return "";
}

// "%.2f m/s" -> decimals 2, unit "m/s"; "%d" -> 0, "". Anything else around the number is kept as
// prefix/suffix text, so the web page shows the same reading as the ImGui slider.
struct Display {
    int decimals = 0;
    std::string prefix, suffix;
};
Display parseFormat(const char* format) {
    Display d;
    const std::string f = format;
    const std::size_t pct = f.find('%');
    if (pct == std::string::npos) return d;
    d.prefix = f.substr(0, pct);
    std::size_t i = pct + 1;
    if (i < f.size() && f[i] == '.') {
        ++i;
        int n = 0;
        while (i < f.size() && f[i] >= '0' && f[i] <= '9') n = n * 10 + (f[i++] - '0');
        d.decimals = n;
    }
    if (i < f.size()) ++i; // the conversion letter
    d.suffix = f.substr(i);
    return d;
}

} // namespace

void keepFireOrdered(Params::Fire& f) {
    f.lifeMax = std::max(f.lifeMax, f.lifeMin);
    f.upSpeedMax = std::max(f.upSpeedMax, f.upSpeedMin);
    f.stop2 = std::max(f.stop2, f.stop1 + 0.01f);
}

void keepSmokeOrdered(Params::Smoke& s) {
    s.lifeMax = std::max(s.lifeMax, s.lifeMin);
    s.size1 = std::max(s.size1, s.size0);
}

void keepFlickerOrdered(Params::Flicker& f) { f.gustIntervalMax = std::max(f.gustIntervalMax, f.gustIntervalMin); }

const std::vector<ParamSection>& paramSections() { return kSections; }
const std::vector<ParamInfo>& paramInfos() { return kParams; }

const ParamInfo* findParam(const Params& params, const void* address) {
    const auto& m = byOffset();
    const auto it = m.find(offsetIn(params, address));
    return it == m.end() ? nullptr : it->second;
}

const ParamInfo* findParam(const std::string& id) {
    const auto& m = byId();
    const auto it = m.find(id);
    return it == m.end() ? nullptr : it->second;
}

SetResult setNumber(Params& params, const std::string& id, double value) {
    const ParamInfo* info = findParam(id);
    if (!info) return SetResult::UnknownId;
    if (!std::isfinite(value)) return SetResult::OutOfRange;
    void* f = info->field(params);
    switch (info->kind) {
    case ParamKind::Color: return SetResult::WrongKind;
    case ParamKind::Bool:
        if (value != 0.0 && value != 1.0) return SetResult::OutOfRange;
        *static_cast<bool*>(f) = value == 1.0;
        break;
    case ParamKind::Float:
        if (value < info->min || value > info->max) return SetResult::OutOfRange;
        *static_cast<float*>(f) = static_cast<float>(value);
        break;
    case ParamKind::Int:
    case ParamKind::Seed:
        if (value != std::floor(value) || value < info->min || value > info->max) return SetResult::OutOfRange;
        if (info->kind == ParamKind::Int)
            *static_cast<int*>(f) = static_cast<int>(value);
        else
            *static_cast<unsigned*>(f) = static_cast<unsigned>(value);
        break;
    }
    keepOrdered(params);
    return SetResult::Ok;
}

SetResult setColor(Params& params, const std::string& id, double r, double g, double b) {
    const ParamInfo* info = findParam(id);
    if (!info) return SetResult::UnknownId;
    if (info->kind != ParamKind::Color) return SetResult::WrongKind;
    for (double c : {r, g, b})
        if (!std::isfinite(c) || c < 0.0 || c > static_cast<double>(FLT_MAX)) return SetResult::OutOfRange;
    *static_cast<glm::vec3*>(info->field(params)) =
        glm::vec3(static_cast<float>(r), static_cast<float>(g), static_cast<float>(b));
    return SetResult::Ok;
}

bool resetSection(Params& params, const std::string& sectionId) {
    const bool known = std::any_of(kSections.begin(), kSections.end(),
                                   [&](const ParamSection& s) { return sectionId == s.id; });
    if (!known) return false;
    Params defaults;
    for (const ParamInfo& info : kParams) {
        if (sectionId != info.section) continue;
        void* dst = info.field(params);
        const void* src = info.field(defaults);
        switch (info.kind) {
        case ParamKind::Float: *static_cast<float*>(dst) = *static_cast<const float*>(src); break;
        case ParamKind::Int: *static_cast<int*>(dst) = *static_cast<const int*>(src); break;
        case ParamKind::Bool: *static_cast<bool*>(dst) = *static_cast<const bool*>(src); break;
        case ParamKind::Color: *static_cast<glm::vec3*>(dst) = *static_cast<const glm::vec3*>(src); break;
        case ParamKind::Seed: *static_cast<unsigned*>(dst) = *static_cast<const unsigned*>(src); break;
        }
    }
    return true;
}

std::string schemaJson() {
    std::string out = "{\"version\":";
    appendNumber(out, kSchemaVersion);
    out += ",\"sections\":[";
    bool first = true;
    for (const ParamSection& s : kSections) {
        if (!first) out += ',';
        first = false;
        out += "{\"id\":";
        appendEscaped(out, s.id);
        out += ",\"tab\":";
        appendEscaped(out, s.tab);
        out += ",\"label\":";
        appendEscaped(out, s.label);
        out += ",\"defaultOpen\":";
        out += s.defaultOpen ? "true" : "false";
        out += '}';
    }
    out += "],\"params\":[";
    Params defaults;
    first = true;
    for (const ParamInfo& info : kParams) {
        if (!info.web) continue;
        if (!first) out += ',';
        first = false;
        out += "{\"id\":";
        appendEscaped(out, info.id);
        out += ",\"kind\":";
        appendEscaped(out, kindName(info.kind));
        out += ",\"section\":";
        appendEscaped(out, info.section);
        out += ",\"group\":";
        appendEscaped(out, info.group);
        out += ",\"label\":";
        appendEscaped(out, info.label);
        if (info.kind == ParamKind::Float || info.kind == ParamKind::Int || info.kind == ParamKind::Seed) {
            const Display d = parseFormat(info.format);
            out += ",\"min\":";
            appendNumber(out, info.min);
            out += ",\"max\":";
            appendNumber(out, info.max);
            out += ",\"decimals\":";
            appendNumber(out, d.decimals);
            out += ",\"prefix\":";
            appendEscaped(out, d.prefix.c_str());
            out += ",\"suffix\":";
            appendEscaped(out, d.suffix.c_str());
            out += ",\"logarithmic\":";
            out += info.logarithmic ? "true" : "false";
        }
        out += ",\"default\":";
        appendValue(out, info, defaults);
        out += '}';
    }
    out += "]}";
    return out;
}

std::string valuesJson(const Params& params) {
    Params& p = const_cast<Params&>(params); // the accessors take a mutable Params; nothing is written
    std::string out = "{";
    bool first = true;
    for (const ParamInfo& info : kParams) {
        if (!info.web) continue;
        if (!first) out += ',';
        first = false;
        appendEscaped(out, info.id);
        out += ':';
        appendValue(out, info, p);
    }
    out += '}';
    return out;
}

} // namespace ui
