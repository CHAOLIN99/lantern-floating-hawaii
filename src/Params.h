#pragma once

#include <glm/glm.hpp>

// Every tweakable value lives here, grouped by UI section. Each section's default
// member initializers are the "Reset" values used by DebugUI.
struct Params {
    struct Scene {
        float timeScale = 1.0f; // 0..3
        bool paused = false;
        // Sun direction: elevation above the horizon, azimuth measured from -Z toward +X.
        float sunElevationDeg = 0.8f;
        float sunAzimuthDeg = -14.0f;
    } scene;

    struct Camera {
        float fovDeg = 45.0f;
        float nearZ = 0.1f;
        float farZ = 5000.0f;
        float lookSensitivity = 0.004f; // radians per screen point of mouse drag
        float flySpeed = 5.0f;          // m/s
        float flyBoost = 4.0f;          // speed multiplier while Shift is held
        float scrollSpeedFactor = 1.15f; // fly speed multiplier per scroll step

        // "Reference shot": low camera a few meters above the water; the horizon sits high in the
        // frame (about 15% from the top) like in the photo.
        glm::vec3 referencePos{0.0f, 3.0f, 6.0f};
        float referenceYawDeg = 0.0f;
        float referencePitchDeg = -14.5f;
        float referenceFovDeg = 45.0f;

        // Orbit start view.
        glm::vec3 orbitTarget{0.0f, 0.0f, 0.0f};
        float orbitYawDeg = 30.0f;
        float orbitPitchDeg = -25.0f;
        float orbitDistance = 25.0f;
    } camera;

    // Procedural sunset sky (linear HDR colors). Uploaded as the SkyBlock UBO.
    struct Sky {
        // More saturated than the plan's (1.6, 0.7, 0.25): ACES desaturates bright values, and this
        // lands on the photo's horizon orange (~243, 160, 83 sRGB) after tone mapping.
        glm::vec3 horizonColor{1.9f, 0.46f, 0.1f};
        glm::vec3 midColor{0.6f, 0.3f, 0.18f}; // peach
        glm::vec3 topColor{0.12f, 0.14f, 0.2f};  // dusky blue-grey
        float midElevationDeg = 6.0f;
        float topElevationDeg = 25.0f;
        float antiSunHorizon = 0.35f; // horizon brightness on the side facing away from the sun

        glm::vec3 sunColor{1.0f, 0.42f, 0.12f};
        float sunDiscIntensity = 12.0f;
        float sunDiscRadiusDeg = 0.5f;
        float haloIntensity = 1.2f; // tight halo around the disc
        float haloPower = 250.0f;
        float glowIntensity = 0.35f; // wide glow over the sunny half of the sky
        float glowPower = 10.0f;

        float cloudLowDeg = 2.0f;      // bottom of the cloud band
        float cloudHighDeg = 40.0f;    // top of the cloud band
        float cloudLowFadeDeg = 1.0f;  // soft lower edge
        float cloudHighFadeDeg = 25.0f; // long upper fade, so the band's top never shows as a line
        float cloudCoverage = 0.76f;
        float cloudSoftness = 0.25f;
        float cloudScale = 0.9f;
        float cloudCurvature = 0.06f; // keeps the cloud plane projection finite at the horizon
        float cloudSpeed = 0.004f;    // drift in noise units per second
        glm::vec3 cloudColor{0.12f, 0.1f, 0.1f}; // dark grey-brown underside
        float cloudEdgeGlow = 2.5f;   // sun light leaking through thin cloud edges
        float cloudUnderGlow = 0.5f;  // horizon light on the band's lower edge
    } sky;

    // Gerstner wave set (§5.1). WaveModel regenerates the waves whenever any of these change.
    struct Waves {
        int count = 8; // 1..16
        unsigned seed = 1;
        float amplitudeScale = 1.0f;
        float wavelengthScale = 1.0f;
        // Main travel direction, azimuth from -Z toward +X (same convention as the sun): away from
        // the reference camera, toward the horizon.
        float windDirDeg = 10.0f;
        float spreadDeg = 35.0f;   // per-wave directions within +-spread of the wind
        float steepness = 0.6f;    // Gerstner Q, lowered automatically so that sum(Q k A) <= 0.9
        float minWavelength = 0.6f; // m
        float maxWavelength = 12.0f;
        float minAmplitude = 0.01f; // m, paired with the shortest wave
        float maxAmplitude = 0.12f; // paired with the longest wave
        float wavelengthJitter = 0.15f; // random +- fraction applied to each wavelength
        // Geometric anti-aliasing: each wave's amplitude fades to 0 between these distances from the
        // camera, measured in multiples of its own wavelength (CPU and GPU use the same fade).
        float fadeStartWavelengths = 10.0f;
        float fadeEndWavelengths = 20.0f;

        bool showMarkers = true; // markers from the CPU-vs-GPU check
    } waves;

    // Distant shoreline ridge on the right with city lights at its base.
    struct Shore {
        // Layout: changing any of these rebuilds the meshes.
        unsigned seed = 7;
        float startAzimuthDeg = 4.0f; // left tip of the headland, seen from the origin
        float endAzimuthDeg = 72.0f;
        float startDistance = 1700.0f; // m
        float endDistance = 750.0f;    // m
        float maxHeightDeg = 2.4f;     // peak angular height seen from the origin
        int lightCount = 150;

        // Look.
        glm::vec3 baseColor{0.004f, 0.006f, 0.012f};
        glm::vec3 crestColor{0.010f, 0.011f, 0.018f};
        float haze = 0.15f; // fraction of the water fog applied to the ridge
        glm::vec3 lightColor{1.0f, 0.62f, 0.3f};
        float lightIntensity = 9.0f;
        float lightSizePx = 3.0f; // sprite diameter at 720p (scaled with framebuffer height)
        float lightFlicker = 0.15f;
        float lightFlickerSpeed = 2.5f;
    } shore;

    struct Rendering {
        float exposure = 0.8f;
        float bloomStrength = 0.6f;
        float bloomThreshold = 1.0f;
        float bloomKnee = 0.5f;   // soft-threshold width
        float bloomRadius = 1.0f; // upsample tent radius in texels
        float bloomClamp = 64.0f; // caps very bright pixels before blurring
        float vignette = 0.25f;

        glm::vec3 waterDeepColor{0.01f, 0.03f, 0.06f};
        float fresnelF0 = 0.02f;
        float fogDensity = 0.00025f; // 1/m
        float reflectionSunScale = 0.5f; // scales the sun disc seen in the reflected sky
        // Sun specular on the analytic wave normal: a sharp highlight and a wide glow (Blinn-Phong).
        float sunSpecIntensity = 6.0f;
        float sunSpecPower = 900.0f;
        float sunGlowIntensity = 0.25f;
        float sunGlowPower = 40.0f;

        // Camera-centered water grid (changing these rebuilds the mesh): a high-detail inner patch
        // snapped to its cell size, then nested square rings that grow out to the half-size.
        float waterCellSize = 0.25f;  // m
        int waterInnerCells = 256;    // cells across the inner patch
        float waterRingStretch = 1.5f; // ring radial step / tangential vertex spacing
        float waterHalfSize = 4000.0f; // m, outer edge of the grid
        bool wireframeWater = false;

        bool showGrid = false;
        float gridExtent = 50.0f;  // half-size of the debug grid, m
        float gridSpacing = 1.0f;  // m
        float gridFadeDistance = 60.0f;
        bool vsync = true;
    } rendering;
};
