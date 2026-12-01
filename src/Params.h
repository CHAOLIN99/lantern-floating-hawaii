#pragma once

#include <glm/glm.hpp>

// Every tweakable value lives here, grouped by UI section. Each section's default
// member initializers are the "Reset" values used by DebugUI.
struct Params {
    // Ephemeral (--demo only): forces one CollapsingHeader open so the parameter sweep is on screen.
    // 0 = normal defaults; 1 = Fire; 2 = Flow; 3 = Waves.
    int demoUiFocus = 0;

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

        // "High view" (orbit): 30–60 m up, looking toward the horizon (pitch ~−15..−25°), so the
        // horizon sits in the top third — not a nadir look-down. Camera XZ stays near the reference
        // so the play strip still covers the same water.
        glm::vec3 highTarget{0.0f, 0.0f, -90.0f};
        float highYawDeg = 0.0f;
        float highPitchDeg = -20.0f;
        float highDistance = 130.0f; // height ≈ distance·sin(|pitch|) ≈ 44 m

        // "Follow lantern" (orbit): keeps the orbit target on one lantern near the camera, to watch
        // its flame up close while it bobs and drifts.
        float followYawDeg = 28.0f;
        float followPitchDeg = -8.0f;
        float followDistance = 0.95f; // close enough that the candle and teardrop flame read clearly
    } camera;

    // Procedural sunset sky (linear HDR colors). Uploaded as the SkyBlock UBO.
    struct Sky {
        // Boosted saturation: ACES desaturates bright values, and this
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

    // Gerstner wave set. WaveModel regenerates whenever these change.
    struct Waves {
        int count = 28; // 1..32
        unsigned seed = 1;
        float amplitudeScale = 1.0f;
        float wavelengthScale = 1.0f;
        // Main travel direction, azimuth from -Z toward +X (same convention as the sun): away from
        // the reference camera, toward the horizon.
        float windDirDeg = 10.0f;
        float spreadDeg = 85.0f; // per-wave directions within ±spread, weighted cos² toward wind
        float steepness = 0.58f; // Gerstner Q (pointed crests); auto-clamped so sum(Q k A) ≤ 0.6
        float minWavelength = 0.6f; // m (log-uniform; finer scales are detail normals only)
        float maxWavelength = 14.0f; // gentle swell from the ~3 m reference camera (no wall crest)
        float minAmplitude = 0.001f; // soft floor after the spectrum (m)
        float maxAmplitude = 0.10f;  // soft clamp after the spectrum (m)
        float wavelengthJitter = 0.12f; // random ± fraction applied to each wavelength
        // JONSWAP spectrum → per-wave amplitude.
        float windSpeed = 4.6f;     // U10, m/s; calm-harbor peak inside 0.6–14 m
        float jonswapGamma = 3.1f;  // peak enhancement
        float spectrumScale = 0.62f; // overall energy into Gerstner amplitudes
        // Geometric anti-aliasing: each wave's amplitude fades to 0 between these distances from the
        // camera, measured in multiples of its own wavelength (CPU and GPU use the same fade).
        float fadeStartWavelengths = 10.0f;
        float fadeEndWavelengths = 20.0f;

        // Dispersive detail normals (look only; looping Tessendorf slope array, not CPU buoyancy).
        // Two non-integer UV scales with large relative rotations; time blends array layers so the
        // pattern evolves at ω=√(gk) instead of rigidly scrolling.
        bool detailNormals = true;
        float detailStrength = 0.085f;
        float detailScale0 = 0.125f; // 1/m — matches 8 m bake tile
        float detailScale1 = 0.34f;  // ~2.72× layer 0 (non-integer)
        float detailScale2 = 0.0f;   // off by default (two scales as recommended)
        float detailAngle0Deg = 11.0f;  // UV + slope rotation from -Z toward +X
        float detailAngle1Deg = -47.0f; // ~58° from layer 0
        float detailAngle2Deg = 79.0f;  // unused while scale2 == 0
        float detailFadeStart = 8.0f;  // m: full detail
        float detailFadeEnd = 48.0f;   // m: fade early so far water cannot waffle / band
        float detailVariance = 0.60f;  // scales faded detail slope variance into σ²

        bool showMarkers = true; // markers from the CPU-vs-GPU check
    } waves;

    // Surface current that carries the lanterns: u = drift + curl swirl + Stokes drift.
    struct Flow {
        float driftSpeed = 0.15f; // m/s
        float driftDirDeg = 0.0f; // azimuth from -Z toward +X: straight away from the reference camera
        // Divergence-free swirl s * curl(psi(x f, z f, t tau)), psi = 3D simplex noise. The curl is
        // normalized by its rms magnitude, so `curlStrength` is the rms swirl speed.
        float curlStrength = 0.25f;  // s, m/s
        float curlFrequency = 0.05f; // f, 1/m
        float curlTimeScale = 0.05f; // tau: how fast the eddy pattern changes
        unsigned curlSeed = 1;
        float stokesMultiplier = 1.0f; // times sum(omega k A^2 D) of the wave set

        // Debug view: arrows of u on the water, on a grid snapped to the spacing.
        bool showArrows = false;
        float arrowSpacing = 2.5f;     // m
        float arrowExtent = 50.0f;     // m, half-size of the arrow grid
        float arrowSeconds = 4.0f;     // arrow length = |u| * this
        float arrowFadeDistance = 90.0f; // m

        // Debug view: the recent path of every lantern (recorded all the time, drawn when shown).
        bool showTrails = false;
        float trailSeconds = 40.0f;  // trail length in sim time
        float trailInterval = 0.5f;  // s between recorded points
    } flow;

    // Lantern population, spawning, and recycling.
    struct Lanterns {
        int count = 200; // 20..500
        unsigned seed = 1;
        float minSize = 0.25f; // m, edge of the paper body
        float maxSize = 0.45f;
        float farSizeScale = 0.75f; // size multiplier for lanterns spawned at the far end of the strip
        // Play area: a strip anchored at the camera XZ, pointing along the drift direction.
        float stripLength = 400.0f; // m ahead of the camera
        float stripWidth = 120.0f;  // m
        float stripBack = 10.0f;    // m behind the camera
        // Target density along the strip ~ d^-falloff for distance d ahead of the camera (1 = equal
        // counts per doubling of distance); near the camera, where the current empties the water
        // faster than that can be kept, it follows an inflow instead (see LanternSim.cpp). Respawns
        // are placed so the steady state matches: some deeper in the strip, the rest in an entry
        // zone `entryDepth` m deep in front of `spawnNear` (mostly below the reference view), from
        // where they drift into view. The lateral offset stays inside a wedge that widens with d.
        float spawnNear = 4.0f; // m
        float spawnFalloff = 0.8f;
        float entryDepth = 3.0f; // m
        float spawnWedgeHalfWidth = 3.0f; // m at the camera
        float spawnWedgeSlope = 0.8f;     // extra half-width per meter of distance
        // Lifespan = minLife + an exponential with mean (meanLife - minLife). Memoryless deaths keep
        // the steady-state density that the respawn placement is computed for.
        float minLife = 10.0f;  // s
        float meanLife = 165.0f; // s
        float fadeTime = 1.0f; // s, fade in after a spawn and out before a recycle
    } lanterns;

    struct LanternPhysics {
        float buoyancyK = 40.0f;      // 1/s^2
        float buoyancyDamping = 0.7f; // damping ratio: c = 2 sqrt(k) * ratio
        float draft = 0.5f;           // submerged fraction of the float's height
        float tiltK = 40.0f;          // 1/s^2
        float tiltDamping = 0.7f;
        float tiltLimitDeg = 20.0f;
        float tiltRefSize = 0.25f; // lanterns bigger than this tilt less (target tilt scaled by ref / size)
        float drag = 1.5f;         // 1/s
        float wanderSpeed = 0.03f; // m/s, per-lantern random wander on top of the current
        float wanderFrequency = 0.03f; // Hz
        // Yaw spin: the yaw rate relaxes toward yawSpin * vorticity of the flow at the lantern
        // (0.5 = the local rotation rate of the water itself) at `yawDamping` per second.
        float yawSpin = 0.5f;
        float yawDamping = 0.5f; // 1/s
        bool collisions = true;
        int collisionIterations = 3;
        // Collision radius in units of size: the float's half-diagonal (0.65 sqrt(2) = 0.92), so rotated
        // floats cannot overlap at the corners.
        float collisionRadius = 0.92f;
        float restitution = 0.1f;
        bool showCollisionCircles = false;
    } lanternPhysics;

    // Lantern materials. The glow is scaled by each lantern's smoothed flicker (mean ~0.9).
    struct LanternLook {
        glm::vec3 paperCream{1.0f, 0.85f, 0.6f}; // per-lantern tint is picked between these two
        glm::vec3 paperOrange{1.0f, 0.6f, 0.3f};
        glm::vec3 candleColor{1.0f, 0.6f, 0.25f}; // warm candle light
        float glow = 5.5f;          // HDR candle light transmitted through the paper, at flicker 1
        float glowRadius = 0.38f;   // falloff distance from the candle, in lantern sizes
        float glowVariation = 0.15f; // +- per-lantern glow
        float paperAlpha = 0.86f;   // base opacity of the outward paper panels
        // Near the wick the paper thins and gets a brighter local emissive spot so the flame reads
        // through without washing the whole panel white.
        float paperAlphaNearFlame = 0.42f;
        float flameWindow = 0.36f;    // lantern sizes: radius of the thinner / brighter patch
        float flameSpotBoost = 1.2f;  // extra emissive multiply at the wick (falls off with flameWindow)
        float flameBloom = 0.5f;      // near paper glow where the view ray passes the flame (x candle light)
        float paperAlbedo = 0.6f;
        float fibre = 0.25f;        // strength of the paper fibre pattern
        float textChance = 0.35f;   // chance that a panel carries a column of dark glyphs
        glm::vec3 floatColor{0.42f, 0.36f, 0.29f}; // pale weathered board
        glm::vec3 frameColor{0.035f, 0.022f, 0.015f};
        glm::vec3 cordColor{0.62f, 0.56f, 0.45f}; // pale twine around the bottom of the paper
        glm::vec3 blossomColor{0.78f, 0.75f, 0.68f}; // small pale flowers heaped on the board
        glm::vec3 leafColor{0.05f, 0.07f, 0.035f};   // dark foliage under them
        glm::vec3 candleWaxColor{0.14f, 0.09f, 0.05f}; // dark wax body under the flame (readable through paper)
        float ambient = 1.0f;       // hemisphere sky/water light
        float sunDiffuse = 1.0f;
        float candleOnWood = 1.0f;  // candle light on the float and the frame's inner faces
        float woodGrain = 0.35f;    // +- albedo variation along the float's grain
        float wetDarkening = 0.55f; // albedo multiplier of the float's sides below the waterline
    } lanternLook;

    // Per-lantern candle flicker: f = base + amplitude (0.12 fbm(t 3.1 speed) + 0.06 fbm(t 11.7 speed))
    // + gust, clamped to [0.6, 1.2]. Drives the fire spawn rate and size and the paper glow.
    struct Flicker {
        float base = 0.9f;
        float amplitude = 1.0f; // scales both fbm terms
        float speed = 1.0f;     // scales both fbm frequencies
        // Gusts: Poisson events; each lantern's mean interval lies between these (picked by its seed).
        float gustIntervalMin = 8.0f;  // s
        float gustIntervalMax = 20.0f; // s
        float gustDuration = 0.3f;     // s
        float gustDepth = 0.3f;        // f drops by up to this
        float glowSmoothing = 0.05f;   // s, time constant of the paper-glow follower
    } flicker;

    // Distance LOD for fire, smoke, and far glow billboards. Tier sizes are counts of the
    // nearest lanterns; changing them blends over `blendTime` so nothing pops.
    struct Lod {
        int nearCount = 40; // full particle flame + smoke
        int midCount = 80;  // reduced fire rate, bigger sprites, no smoke
        // The rest are far: one flicker-scaled glow billboard inside the paper, no particles.
        float blendTime = 0.5f; // s
        float midSpawnRate = 18.0f; // particles/s per mid-tier lantern at flicker 1
        float midSpriteScale = 1.6f; // mid-tier sprites are this times the near birth size
        // Far-tier glow billboard (lantern sizes for diameter; HDR intensity).
        float farGlowSize = 0.35f;
        float farGlowIntensity = 2.2f;
        glm::vec3 farGlowColor{4.0f, 2.6f, 0.9f};
    } lod;

    // Candle fire: CPU particles in lantern-local space, measured in lantern sizes (the paper
    // body's edge), so a flame keeps its shape on every lantern. Speeds are sizes/s, accelerations sizes/s^2.
    // Which lanterns burn is decided by Params::Lod (near + mid tiers).
    struct Fire {
        bool enabled = true;
        int capacity = 20000;    // shared particle pool size (fire + smoke; changing it clears the pool)
        float flameSize = 1.0f;  // scales emitter speeds, forces, and sprite sizes together
        float spawnRate = 70.0f; // particles/s per near-tier lantern at flicker 1
        float lifeMin = 0.32f;   // s
        float lifeMax = 0.55f;
        float upSpeedMin = 0.32f; // initial rise speed
        float upSpeedMax = 0.55f;
        float sideSpeed = 0.045f; // random initial sideways speed (max)
        float wickRadius = 0.016f; // particles start within this radius of the wick
        float buoyancy = 1.4f;     // upward acceleration (along world up, so the flame stays upright)
        float turbulence = 1.2f;   // sideways curl-noise acceleration (rms), grows toward the tip
        float turbulenceFrequency = 7.0f; // noise cells per lantern size
        float turbulenceSpeed = 4.0f;     // how fast the noise rises through the flame (cells/s)
        float centerPull = 45.0f;  // spring toward the lantern's vertical axis (teardrop shape), 1/s^2
        float sideDrag = 2.6f;     // damping of sideways velocity, 1/s
        float spriteSize = 0.17f; // sprite diameter at birth (x flicker), lantern sizes
        float growth = 1.7f;       // peak size at mid-life, multiple of the birth size; then shrinks to 0
        float topFraction = 0.70f; // above this fraction of the inner height particles age faster
        float topAgeRate = 3.5f;
        // Containment uses this fraction of the sprite diameter as a core radius (not the full
        // stretched bound), so large soft sprites are not culled the moment they are born.
        float containmentCore = 0.15f;
        // Halo: one soft additive glow around each flame (near and mid tiers), scaled by the flicker,
        // standing in for the light the flame scatters into the air and paper around it.
        float haloSize = 0.55f;      // diameter, lantern sizes
        float haloLift = 0.07f;      // center above the wick, lantern sizes
        float haloIntensity = 0.45f; // HDR, times the far-glow color

        // Look, following a real candle flame from the wick up: a dim blue base, the bright yellow
        // luminous body, then an orange tip. Keep the body warm-yellow (not HDR-white) so additive
        // overlap still leaves an orange tip after ACES; intensity punches through the paper window.
        glm::vec3 color0{0.35f, 0.55f, 1.6f}; // life 0: dim blue base at the wick
        glm::vec3 color1{3.8f, 2.9f, 1.1f};   // stop1: bright warm yellow-white body
        glm::vec3 color2{3.0f, 1.1f, 0.18f};  // stop2: yellow-orange
        glm::vec3 color3{1.2f, 0.2f, 0.02f};  // life 1: orange-red tip (alpha 0)
        float stop1 = 0.14f;
        float stop2 = 0.45f;      // alpha fades out from here to the end of life
        float intensity = 0.7f;  // per-sprite brightness (sprites add up; low enough not to clip to white)
        float stretch = 1.75f;    // sprites are this much taller than wide (teardrop)
        float softDistance = 0.0f; // soft fade off for fire: float/candle depth would eat the base
        float minPixels = 1.5f;   // smaller sprites are enlarged to this diameter with their energy conserved
    } fire;

    // Smoke wisps from the top of near-tier lanterns. World-space particles so they trail
    // behind drifting lanterns. Drawn with normal alpha blending, sorted back to front.
    struct Smoke {
        bool enabled = true;
        float spawnRate = 4.0f; // /s × (1.3 − flicker); more smoke when the flame dips
        float lifeMin = 2.0f;   // s
        float lifeMax = 4.0f;
        float riseSpeed = 0.15f; // m/s terminal rise
        float drag = 0.8f;       // 1/s: relaxes velocity toward (wind.xz, riseSpeed)
        float windStrength = 1.0f; // multiplier on the surface current's horizontal push
        float turbulence = 0.25f;  // curl-noise acceleration, m/s^2
        float turbulenceFrequency = 0.4f; // 1/m
        float turbulenceSpeed = 0.15f;    // noise cells/s along Y
        float size0 = 0.05f; // m, birth diameter
        float size1 = 0.4f;  // m, end-of-life diameter
        float maxAlpha = 0.08f;
        glm::vec3 color{0.25f, 0.22f, 0.2f}; // warm grey lit from below
        float softDistance = 0.08f; // m
        float minPixels = 1.5f;
        float stretch = 1.15f;
    } smoke;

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

    // Planar reflection: the scene above the water, seen by the camera mirrored about y = 0,
    // into a reduced-resolution HDR target that the water samples with a wave-normal offset.
    struct Reflection {
        bool enabled = true;
        float resolutionScale = 0.5f; // of the framebuffer size
        float clipOffset = 0.3f;      // m: geometry above y = -this is kept (lanterns ride the wave troughs)
        // Screen-uv offset per unit of horizontal normal tilt: across the view and along it.
        // Modest vertical distort wobbles streaks under lanterns (photo); large values detached them.
        float distortH = 0.022f;
        float distortV = 0.09f; // wave breakup of streaks
        float blurH = 0.9f; // separable Gaussian radius in texels of the reflection target
        float blurV = 1.8f; // short vertical smear in the reflection FBO (~1.5–3 lantern heights)
        float strength = 5.6f; // scales the reflected objects (the sky reflection is analytic)
        // Lower bound on the Fresnel weight of reflected objects. The photo's camera is lower than the
        // reference shot's, so its near water reflects at more grazing angles than ours does.
        float minFresnel = 0.26f;
        bool showTexture = false; // shows the reflection target in the panel
    } reflection;

    // Interactive ripple height field (Tessendorf iWave): a dispersive deep-water
    // convolution on a GPU texture that follows the camera. Lanterns and mouse clicks disturb it; the
    // water and the lanterns' buoyancy read it.
    struct Ripples {
        bool enabled = true;
        float gravity = 9.81f; // m/s²: restoring strength in the iWave update (scaled by 1/cell)
        float alpha = 0.35f;   // 1/s: velocity damping (Tessendorf α); low enough that rings last ~2–4 s
        // Capillary length (m) added to the vertical-derivative kernel (ω² = gk + (σ/ρ)k³). 0 = gravity
        // only. A few centimeters makes the shortest rings race ahead of the swell.
        float capillaryLength = 0.08f;
        // Lanterns push the water by their vertical velocity: a narrow Gaussian velocity impulse of peak
        // -strength * vy (a float moving down raises the water) and radius `lanternSplatRadius` * size.
        float lanternSplat = 0.25f;
        float lanternSplatRadius = 0.30f;
        // A left click drops a narrow, shallow downward velocity impulse (not a height jump).
        float mouseSplatRadius = 0.09f; // m, Gaussian sigma (~1.5 texels)
        float mouseSplatDepth = 0.03f;  // m: integrated dip depth of the impulse
        int impulseSteps = 2;           // spread the velocity impulse over this many fixed steps
        bool feedLanterns = true; // lanterns add the read-back ripple height to their buoyancy target
        // Placement: the field's center follows a point this far ahead of the camera, jumping by whole
        // texels once that point is more than `recenterDistance` away.
        float aheadDistance = 8.0f;    // m (field is 32 m)
        float recenterDistance = 4.0f; // m
        float fadeWidth = 2.0f;        // m: ripples fade out over this width at the visible region's rim
        bool showTexture = false;      // preview of the field in the panel
    } ripples;

    // Lantern point lights: the nearest lit lanterns light the water (specular) and the
    // neighbouring lanterns' wood and paper (diffuse).
    struct Lights {
        int count = 16;       // 0..16 active lights
        float radius = 4.0f;  // m: smooth range falloff reaches 0 here
        float selectBand = 2.0f; // m: lights fade out over this distance before the first unselected lantern
        float intensity = 0.8f; // at flicker 1, before the 1/d^2 falloff
        glm::vec3 color{1.0f, 0.6f, 0.25f};
        float height = 0.6f;  // light position above the float bottom, in lantern sizes (the glowing paper's middle)
        float coreRadius = 0.15f; // m: softens 1/d^2 near the light
        float waterSpecular = 1.6f;
        float waterShininess = 180.0f; // Blinn-Phong exponent on the water (softer column under lanterns)
        float onLanterns = 1.0f;       // diffuse light on neighbouring lanterns
    } lights;

    struct Rendering {
        float exposure = 0.8f;
        float bloomStrength = 0.6f;
        float bloomThreshold = 1.0f;
        float bloomKnee = 0.5f;   // soft-threshold width
        float bloomRadius = 1.0f; // upsample tent radius in texels
        float bloomClamp = 64.0f; // caps very bright pixels before blurring
        float vignette = 0.25f;

        glm::vec3 waterDeepColor{0.006f, 0.02f, 0.055f}; // dark navy, as in the reference photo
        float fresnelF0 = 0.018f;
        float fogDensity = 0.00028f; // 1/m
        float reflectionSunScale = 0.45f; // scales the sun disc seen in the reflected sky
        // Sun specular on the analytic wave normal: scales of the GGX glitter path.
        float sunSpecIntensity = 14.0f;
        float sunGlowIntensity = 1.15f; // soft path is far-only; near water uses GGX glints

        // Rough water reflections (Bruneton): filtered Gerstner slope variance → sky blur, wider sun
        // glitter, and mip-blurred planar streaks. Look only; not used by CPU buoyancy.
        // Keep the floor low enough that mid-distance water stays dark navy (not muddy mauve from a
        // huge sky-average cone), but still blur enough to kill thin horizon contour lines.
        float slopeVarianceBase = 0.0006f;      // tiny floor — unresolved waves supply the rest (no viscous sheen)
        float slopeVarianceScale = 0.80f;       // scales σ² from footprint-filtered waves
        float slopeVarianceDistance = 0.000035f; // extra σ² per meter (dissolve far crest bands)
        float skyRoughScale = 3.0f;             // maps √σ² → reflection-cone radius / blend
        float reflectionMipScale = 6.0f;        // planar textureLod across-streak; along uses denser mip
        float reflectionAniso = 4.0f;           // scales capped vertical streak length (~2 lantern heights)

        // Ocean to the horizon: fullscreen far-water fill + mesh edge fade
        // + aerial fog that melts the sea into the sky's horizon color.
        bool farWater = true;
        float meshEdgeFadeStart = 0.38f;     // early blend hides nested-ring horizontal bands from high view
        float horizonFogStrength = 0.92f;    // 0..1 extra fog toward the geometric horizon
        float horizonFogAngleDeg = 5.5f;     // soft join; kills thin horizontal horizon bands

        // Lighting details that sell "real water". Look only.
        // Crest SSS: warm/teal transmission on backlit steep faces. Deep color: lighter/greener
        // when looking down near the camera. Specular AA: screen-space normal variance → σ² so
        // single-pixel sun/lantern sparkles do not flicker between frames.
        glm::vec3 waterSssColor{0.16f, 0.09f, 0.04f}; // warm amber; shader mixes in teal
        float waterSssStrength = 0.45f;
        float waterSssPower = 2.5f;       // backlit falloff (looking toward the sun)
        float waterSssCrestPower = 1.8f;  // steeper faces (low n.y) transmit more
        glm::vec3 waterDeepNadirColor{0.01f, 0.04f, 0.07f}; // slight navy lift looking straight down
        float waterDeepNadirStrength = 0.25f;
        float waterDeepNadirPower = 1.8f;
        float waterDeepNadirFadeM = 60.0f; // meters: nadir tint fades out with distance
        float specularAaScale = 1.0f;      // scales dFdx/dFdy(n) variance into extra σ²
        float specularAaClamp = 0.04f;     // max extra σ² from specular AA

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
