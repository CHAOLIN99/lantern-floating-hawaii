# Real-Time Floating Lantern Simulation

CS 655 final project: a sunset ocean with floating paper lanterns, built in C++17 / OpenGL 4.1 core
(particle fire and smoke, Gerstner waves, flow field, ripples). The full spec is in
[`IMPLEMENTATION_PLAN.md`](IMPLEMENTATION_PLAN.md); progress and decisions are logged in [`NOTES.md`](NOTES.md).

**Current state: milestone M6 (reflections and lantern lighting).**
- **Planar reflection**: the scene above the water (shoreline, city lights, lanterns) is rendered from
  the camera mirrored about the water plane, with a clip plane, into a half-resolution HDR target. The
  target is blurred, and the water samples it at a screen position offset by the wave normal, much more
  vertically than horizontally. Each lantern and city light gets a long, wobbly vertical streak on the
  water, as in the photo. Where no object is reflected, the water keeps its exact per-pixel sky
  reflection.
- **Lantern lights**: the 16 nearest lit lanterns are point lights (one uniform buffer). They add
  specular glitter to the water under each nearby lantern and light the neighbouring lanterns' wood and
  paper. Their intensity is the paper's own flickering glow, so the paper, its reflection, and its light
  flicker together. Lights fade out as they approach the first lantern left out of the set, so nothing
  pops.

From M5:
- **Fire**: every lantern burns a small teardrop flame made of CPU particles simulated in the lantern's own
  space. The particles rise by buoyancy with curl-noise turbulence, change color from white-yellow
  through orange to red, and are drawn as soft additive sprites with a soft-particle depth fade. Each
  particle is removed as soon as its sprite would leave the paper walls. About 5,000 particles are live
  at the defaults, and 12,500 with 500 lanterns.
- **Flicker**: a per-lantern flicker signal (two noise octaves plus random gusts) drives both the flame's
  spawn rate and the paper's glow. The paper's far panels are drawn before the fire and the near panels
  after it, so the flame glows through the paper.

From M4: the lanterns drift on a divergence-free curl-noise current (3D simplex noise, the same
  code on the CPU and in GLSL) plus a uniform drift and the waves' Stokes drift, so they swirl in gentle
  eddies while drifting toward the horizon. Each lantern also spins slowly with the local vorticity. Debug
  views: GPU flow arrows, lantern trails, a high camera, a CPU-vs-GPU flow check, and a lantern-spacing
  readout.

From M3: 200 instanced paper lanterns with spring-damper buoyancy and tilt on the waves, collisions
through a spatial hash (no overlaps), and recycling with fades. From M2: the 8-wave Gerstner ocean (camera-centered grid, analytic normals, Fresnel, sky reflection, sun
specular) and the CPU-vs-GPU wave check. From M1: the procedural sunset sky, the shoreline with city lights,
and HDR bloom + ACES tone mapping. From M0: the fixed-timestep loop and the orbit/fly camera.

| M6 reference shot | Reference photo |
|---|---|
| ![M6 reference shot](docs/screenshots/m6.png) | ![Reference photo](assets/reference/Lantern-floating-Hawaii.jpg) |

![M6 close-up from the follow-lantern camera](docs/screenshots/m6_close.png)

Earlier milestones: [M6 with the panel](docs/screenshots/m6_ui.png), [M5 fire](docs/screenshots/m5.png),
[M5 close-up](docs/screenshots/m5_close.png), [M4 flow arrows](docs/screenshots/m4.png),
[M4 high view](docs/screenshots/m4_high.png).

## Requirements

- macOS on Apple Silicon (OpenGL 4.1 core), Apple clang, CMake ≥ 3.20 (tested with 4.2), Ninja.
- Internet access on the first configure: GLFW 3.4, GLM 1.0.1, Dear ImGui 1.91.9b, and
  `stb_image_write.h` are downloaded with `FetchContent`. GLAD (GL 4.1 core) is checked in under `external/glad`.

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

## Run

```sh
./build/lanterns                      # interactive, orbit camera
./build/lanterns --camera reference   # start at the "Reference shot" camera
./build/lanterns --camera high --flow-arrows --trails   # look down on the current
./build/lanterns --camera lantern     # follow one lantern up close to see its flame
```

Shaders are loaded at runtime from `shaders/` (absolute path baked in by CMake), so the binary can be
started from any directory and shaders can be edited live (press F5).

### Command-line options

| Option | Meaning |
|---|---|
| `--screenshot <file.png>` | Hidden window: render `--frames` frames, save the last one as PNG, exit with code 0 |
| `--frames <N>` | Frames to render in screenshot mode (default 60) |
| `--camera reference\|orbit\|high\|lantern` | Start camera (default `orbit`; `high` looks down on the water ahead; `lantern` follows a nearby lantern from 1.4 m) |
| `--window <W>x<H>` | Window size in screen points (default `1280x720`; the framebuffer is 2× on Retina) |
| `--no-ui` | Start with the ImGui panel hidden (F1 toggles it) |
| `--lanterns <N>` | Number of lanterns (default 200) |
| `--seed <N>` | Lantern seed (placement, sizes, lifespans) |
| `--flow-arrows` | Start with the flow-arrow debug view on |
| `--trails` | Start with lantern trails on |
| `--no-fire` | Start with the fire particles off (the paper glow still flickers) |
| `--no-reflection` | Start with the planar reflection off (the water reflects only the sky) |
| `--lights <N>` | Active lantern point lights, 0–16 (default 16) |
| `--wave-check` | Screenshot mode: run the CPU-vs-GPU wave check on the last frame, print the result, exit with code 3 if it fails |
| `--flow-check` | Screenshot mode: run the CPU-vs-GPU flow check on the last frame, print the result, exit with code 4 if it fails |
| `--help` | Usage |

In screenshot mode each frame advances the simulation by exactly 1/60 s (so output is deterministic) and
vsync is off. At exit the app prints the average frame time, smoothed GPU times for the reflection,
scene, and post-processing passes, the draw-call count, and the water grid size. A `[Reflection]` line
gives the reflection target size and settings. A `[Lights]` line gives the active lights, their
distance range, the distance of the first lantern left out, the sum of the selection weights, and the
glow range of the lit lanterns. It also prints two `[Lanterns]` lines:
- the count, how many are fading in or recycling, respawns so far, lanterns per distance band, and the step
  time;
- contacts resolved, overlaps (now and worst over the run), mean drift speed, tilt, vertical speed, and mean
  distance from the water surface.

Then a `[Flow]` line (uniform current, Stokes drift, swirl strength, the lanterns' rms deviation from the
uniform current, yaw rates, arrows drawn) and a `[Spacing]` line (mean nearest-neighbour distance for all
lanterns and for those < 80 m ahead, with its start value and the min/max ratio to it).

Finally, two `[Fire]` lines and a `[Flicker]` line:
- particles alive and the capacity; min, mean, and max alive after the first 2 s; lanterns burning and
  sprites drawn; emitted, dropped, and culled by containment; fire simulation and sprite-upload time per
  frame;
- containment: the largest sprite reach over the run, as a fraction of the inner half-width and of the
  paper top (≤ 1 means inside);
- the flicker's current mean, min, and max, its range over the run, and the gust counts.

Examples:

```sh
./build/lanterns --screenshot docs/screenshots/m6.png --frames 600 --camera reference --no-ui   # compare with the photo
./build/lanterns --screenshot docs/screenshots/m6_close.png --frames 420 --camera lantern --no-ui
./build/lanterns --screenshot out.png --frames 1200 --camera reference --window 640x360 --no-ui --no-reflection --lights 0   # M5 cost baseline
./build/lanterns --screenshot docs/screenshots/m5.png --frames 600 --camera reference   # fire + flicker panels
./build/lanterns --screenshot docs/screenshots/m5_close.png --frames 420 --camera lantern --no-ui
./build/lanterns --screenshot docs/screenshots/m4.png --frames 7200 --camera reference --flow-arrows --flow-check   # 2 min, panel shows spacing
./build/lanterns --screenshot docs/screenshots/m4_high.png --frames 7200 --camera high --flow-arrows --trails --no-ui
./build/lanterns --screenshot out.png --frames 36000 --camera reference --no-ui --window 320x180   # 10 min of sim time
./build/lanterns --screenshot docs/screenshots/m2_check.png --frames 300 --camera reference --wave-check
./build/lanterns --screenshot out.png --frames 600 --camera reference --window 640x360   # 1280x720 framebuffer on Retina
```

The wave check prints a line like
`[WaveCheck] PASS: 100 points, CPU vs GPU max 6.56e-07 m; vs rendered mesh: 100 covered, max 0.0064 m, ...`.
The flow check prints
`[FlowCheck] PASS: 256 points, CPU vs GPU current max error 1.24e-06 m/s (tolerance 1e-04), max speed 0.763 m/s`.

## Controls

| Input | Action |
|---|---|
| Right mouse drag | Orbit (orbit mode) / look around (fly mode) |
| W A S D + Q / E | Fly forward/left/back/right, down/up (fly mode); hold Shift to go faster |
| Scroll | Zoom (orbit mode) / change fly speed (fly mode) |
| Space | Pause / resume simulation |
| 1 | Jump to the "Reference shot" camera |
| F1 | Show / hide the ImGui panel |
| F5 | Reload all shaders (a failing shader keeps its previous version; errors go to the terminal and panel) |
| F12 | Save a screenshot to `docs/screenshots/` |
| Esc | Quit |

Mouse and keyboard input over the ImGui panel does not move the camera. Orbit/fly can be switched in the
panel's **Camera** section.

### Panel sections

| Section | Controls |
|---|---|
| Performance | FPS, frame-time graph, GPU time (reflection / scene / post), draw calls, water grid size, lanterns drawn, active lantern lights, flow arrows drawn, particles alive / drawn, fire sim and sprite-upload time, sim steps and lantern step time, framebuffer size |
| Reflection | on/off, resolution scale, clip offset, distortion across / vertical, blur across / vertical, object strength, min Fresnel; readout (target size, GPU time); **Show texture** previews the blurred reflection target |
| Lantern lights | active count (0–16), radius, selection band, intensity, color, height above the float, core radius, water specular strength and shininess, light on lanterns; readout (active / candidates, distance range, first lantern left out, weight sum, mean intensity, glow range) |
| Fire | on/off, burning-lantern limit, flame size, spawn rate, life, turbulence, buoyancy, particle cap; *Motion* (rise and side speed, wick radius, turbulence frequency and speed, center pull, side drag, sprite size and growth, top aging, selection fade); *Color over life* (4 colors, 2 stops, intensity, stretch, soft distance, min sprite size); readout (alive, burning, emitted, dropped, culled, timings, max sprite reach in green while inside the paper) |
| Flicker | base, amplitude, speed, gust interval range, gust duration and depth, glow smoothing; readout (mean / min / max, gusts) and a 2 s plot of the nearest lantern's flicker |
| Scene | time scale, pause, sun height and angle, lantern count and seed, **Respawn all** |
| Flow | drift speed and direction, swirl strength / frequency / time scale / seed, Stokes multiplier; readout of the Stokes drift, uniform current, lantern swirl speed and yaw rates; **Show arrows** (spacing, extent, length in seconds, fade distance) and **Show trails** (length, sample interval); **lantern spacing** (mean nearest-neighbour distance vs. start, ratio min/max, green within ±20 %, plot over time); **CPU vs GPU check** |
| Lantern physics | buoyancy and tilt springs (stiffness, damping ratio, draft, tilt limit), drag, wander, yaw spin and yaw damping, collisions (on/off, iterations, radius, restitution, **Show circles**); *Spawning and recycling* (sizes, play strip, spawn falloff and wedge, lifespans, fade time); live readout (overlaps, contacts, drift, tilt, distance bands, respawns) |
| Lantern look | paper tints, candle color and glow, glow radius and variation, paper alpha / albedo / fibre / text, wood colors, ambient, sun, and candle-on-wood strengths |
| Camera | reference shot / orbit view / high view / **Follow lantern**, orbit vs. fly, FOV, fly speed, look sensitivity |
| Waves | amplitude / wavelength scale, wind direction and spread, steepness Q, wave count, seed + Randomize, Σ Q k A readout; spectrum ranges and distance fade; table of generated waves; **CPU vs GPU check** (button, markers toggle, PASS/FAIL and errors) |
| Sky | gradient colors and elevations, sun disc / halo / glow, cloud band, coverage, drift, lighting |
| Shoreline | layout (seed, arc, distance, height, light count; rebuilds the mesh), colors, haze, city-light intensity / size / flicker |
| Rendering | exposure, bloom strength / threshold / knee / radius, vignette, deep-water color, Fresnel F0, fog density, sun in reflection, sun specular and glow, water grid layout (rebuilds the mesh), wireframe water, debug grid, vsync, reload shaders, screenshot |

Performance, Reflection, Lantern lights, and Flicker start open; the other sections start collapsed. Click a header to open
one.

## Layout

```
src/App.*            window, main loop, fixed timestep (1/120 s, ≤ 8 substeps), input
src/Params.h         all tweakable values (one struct per UI section)
src/gfx/             Shader (+ #include, hot reload), Mesh, Framebuffer, GpuTimer, Camera, GL_CHECK, Screenshot
src/sim/WaveModel.*  Gerstner waves on the CPU (height/normal queries); twin of shaders/common/waves.glsl
src/sim/Noise.*      3D simplex noise with gradient and Laplacian; twin of simplex3 in shaders/common/noise.glsl
src/sim/FlowField.*  curl-noise current + drift + Stokes drift, vorticity; twin of shaders/common/flow.glsl
src/sim/LanternSim.* lantern buoyancy, tilt, drift, yaw spin, collisions, recycling, spacing, and statistics
src/sim/SpatialHash.* uniform-grid hash (counting sort, no per-step allocation) for collision queries
src/sim/Flicker.*    per-lantern flicker signal (noise octaves + Poisson gusts) and the smoothed paper glow
src/fx/ParticleSystem.* generic particle pool (free list, swap-remove, templated force/containment update)
src/fx/FireEmitter.* lantern-local fire: emission, buoyancy, curl turbulence, containment, statistics
src/sim/LanternShape.h, Hash.h  lantern proportions shared with the renderer; integer hash helpers
src/render/          Renderer (pass order), Sky, Shoreline (+ city lights), Water (grid + WaveBlock UBO),
                     LanternRenderer (instanced lantern mesh), ParticleRenderer (instanced fire
                     sprites), PlanarReflection (mirrored pass + blur), LightManager (16 nearest
                     lantern lights, LightBlock UBO), WaveCheck (CPU vs GPU check), FlowDebug
                     (flow arrows + CPU vs GPU flow check), LanternTrails, DebugLines,
                     PostProcess (bloom + ACES), DebugGrid
src/ui/DebugUI.*     ImGui panel
shaders/             GLSL 410 core; shared code in shaders/common/ (noise, flow, sky, waves, lighting,
                     lantern, lights, particles, bloom, tonemap)
external/glad/       generated GL 4.1 core loader
docs/screenshots/    milestone screenshots
```

## Rendering pipeline (so far)

1. Upload the `SkyBlock` uniform buffer (sun, sky colors, clouds), shared by the sky, water, and shoreline
   shaders, and the `WaveBlock` uniform buffer (Gerstner waves, phases for this frame, fade origin). Pick
   the 16 nearest lit lanterns and upload them as the `LightBlock` uniform buffer (position, range, color,
   flickering intensity). Upload the lantern instances, sorted back to front.
2. Reflection: draw the shoreline ridge, lantern floats and frames, city lights, and paper panels with the
   camera mirrored about y = 0 and a clip plane at y = −0.3 m, into a half-resolution RGBA16F target
   (alpha = coverage). Then blur it with a separable Gaussian, wider vertically.
3. Draw into an RGBA16F scene buffer with a depth texture: sky (fullscreen, depth 1), shoreline ridge, the
   Gerstner water grid (per-pixel analytic normals, Fresnel sky reflection where no object is reflected,
   the planar reflection sampled with a wave-normal offset stretched vertically, sun specular, lantern-light
   specular, horizon fog), the
   lanterns' floats and frames (one opaque instanced draw), additive city-light sprites, the lanterns' far
   paper panels (alpha-blended, writing depth, dithered fade), a depth copy for the soft particles, the fire
   (one additive instanced sprite draw), the lanterns' near paper panels (alpha-blended over the fire,
   sorted back to front, glowing with the flicker), debug lines (wave-check markers,
   collision circles, lantern trails), and the optional flow arrows (one attribute-less instanced draw;
   the vertex shader evaluates the current and follows the wave surface).
   The lanterns are also lit by their neighbours' point lights.
4. Bloom: a soft-threshold bright pass, then a 5-level downsample/upsample chain.
5. Composite: scene + bloom, then exposure, vignette, ACES tone mapping, sRGB, and dither, into the window.
6. ImGui.
