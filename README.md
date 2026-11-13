# Real-Time Floating Lantern Simulation

CS 655 final project: a sunset ocean with floating paper lanterns, built in C++17 / OpenGL 4.1 core
(particle fire and smoke, Gerstner waves, flow field, ripples). The full spec is in
[`IMPLEMENTATION_PLAN.md`](IMPLEMENTATION_PLAN.md); progress and decisions are logged in [`NOTES.md`](NOTES.md).

**Current state: milestone M3 (lanterns float, no fire yet).**
- **Lanterns**: 200 procedural paper lanterns, drawn with instancing and lit by a constant inner glow.
- **Physics**: each lantern bobs and tilts on the waves with spring-damper buoyancy and tilt, using the
  same Gerstner function as the GPU. It drifts slowly toward the horizon on a constant current with a little
  wander. A spatial hash resolves collisions, so lanterns never overlap.
- **Recycling**: a lantern fades out when it leaves the play strip or reaches the end of its life, then
  fades back in elsewhere. Respawns are placed so the density, which is higher toward the horizon, stays
  steady over time.

From M2: the 8-wave Gerstner ocean (camera-centered grid, analytic normals, Fresnel, sky reflection, sun
specular) and the CPU-vs-GPU wave check. From M1: the procedural sunset sky, the shoreline with city lights,
and HDR bloom + ACES tone mapping. From M0: the fixed-timestep loop and the orbit/fly camera.

![M3 reference shot](docs/screenshots/m3.png)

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
```

Shaders are loaded at runtime from `shaders/` (absolute path baked in by CMake), so the binary can be
started from any directory and shaders can be edited live (press F5).

### Command-line options

| Option | Meaning |
|---|---|
| `--screenshot <file.png>` | Hidden window: render `--frames` frames, save the last one as PNG, exit with code 0 |
| `--frames <N>` | Frames to render in screenshot mode (default 60) |
| `--camera reference\|orbit` | Start camera (default `orbit`) |
| `--window <W>x<H>` | Window size in screen points (default `1280x720`; the framebuffer is 2× on Retina) |
| `--no-ui` | Start with the ImGui panel hidden (F1 toggles it) |
| `--lanterns <N>` | Number of lanterns (default 200) |
| `--wave-check` | Screenshot mode: run the CPU-vs-GPU wave check on the last frame, print the result, exit with code 3 if it fails |
| `--help` | Usage |

In screenshot mode each frame advances the simulation by exactly 1/60 s (so output is deterministic) and
vsync is off. At exit the app prints the average frame time, smoothed GPU times for the scene and
post-processing passes, the draw-call count, and the water grid size. It also prints two `[Lanterns]`
lines:
- the count, how many are fading in or recycling, respawns so far, lanterns per distance band, and the step
  time;
- contacts resolved, overlaps (now and worst over the run), mean drift speed, tilt, vertical speed, and mean
  distance from the water surface.

Examples:

```sh
./build/lanterns --screenshot docs/screenshots/m3.png --frames 600 --camera reference --no-ui
./build/lanterns --screenshot out.png --frames 36000 --camera reference --no-ui --window 320x180   # 10 min of sim time
./build/lanterns --screenshot docs/screenshots/m2_check.png --frames 300 --camera reference --wave-check
./build/lanterns --screenshot out.png --frames 600 --camera reference --window 640x360   # 1280x720 framebuffer on Retina
```

The wave check prints a line like
`[WaveCheck] PASS: 100 points, CPU vs GPU max 6.56e-07 m; vs rendered mesh: 100 covered, max 0.0064 m, ...`.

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
| Performance | FPS, frame-time graph, GPU time (scene / post), draw calls, water grid size, lanterns drawn, sim steps and lantern step time, framebuffer size |
| Scene | time scale, pause, sun height and angle, lantern count and seed, **Respawn all** |
| Flow | drift speed and direction of the current |
| Lantern physics | buoyancy and tilt springs (stiffness, damping ratio, draft, tilt limit), drag, wander, collisions (on/off, iterations, radius, restitution, **Show circles**); *Spawning and recycling* (sizes, play strip, spawn falloff and wedge, lifespans, fade time); live readout (overlaps, contacts, drift, tilt, distance bands, respawns) |
| Lantern look | paper tints, candle color and glow, glow radius and variation, paper alpha / albedo / fibre / text, wood colors, ambient, sun, and candle-on-wood strengths |
| Camera | reference shot / orbit view, orbit vs. fly, FOV, fly speed, look sensitivity |
| Waves | amplitude / wavelength scale, wind direction and spread, steepness Q, wave count, seed + Randomize, Σ Q k A readout; spectrum ranges and distance fade; table of generated waves; **CPU vs GPU check** (button, markers toggle, PASS/FAIL and errors) |
| Sky | gradient colors and elevations, sun disc / halo / glow, cloud band, coverage, drift, lighting |
| Shoreline | layout (seed, arc, distance, height, light count; rebuilds the mesh), colors, haze, city-light intensity / size / flicker |
| Rendering | exposure, bloom strength / threshold / knee / radius, vignette, deep-water color, Fresnel F0, fog density, sun in reflection, sun specular and glow, water grid layout (rebuilds the mesh), wireframe water, debug grid, vsync, reload shaders, screenshot |

Performance and Lantern physics start open; the other sections start collapsed. Click a header to open
one.

## Layout

```
src/App.*            window, main loop, fixed timestep (1/120 s, ≤ 8 substeps), input
src/Params.h         all tweakable values (one struct per UI section)
src/gfx/             Shader (+ #include, hot reload), Mesh, Framebuffer, GpuTimer, Camera, GL_CHECK, Screenshot
src/sim/WaveModel.*  Gerstner waves on the CPU (height/normal queries); twin of shaders/common/waves.glsl
src/sim/LanternSim.* lantern buoyancy, tilt, drift, collisions, recycling, and statistics
src/sim/SpatialHash.* uniform-grid hash (counting sort, no per-step allocation) for collision queries
src/sim/LanternShape.h, Hash.h  lantern proportions shared with the renderer; integer hash helpers
src/render/          Renderer (pass order), Sky, Shoreline (+ city lights), Water (grid + WaveBlock UBO),
                     LanternRenderer (instanced lantern mesh), WaveCheck (CPU vs GPU check), DebugLines,
                     PostProcess (bloom + ACES), DebugGrid
src/ui/DebugUI.*     ImGui panel
shaders/             GLSL 410 core; shared code in shaders/common/ (noise, sky, waves, lighting, lantern,
                     bloom, tonemap)
external/glad/       generated GL 4.1 core loader
docs/screenshots/    milestone screenshots
```

## Rendering pipeline (so far)

1. Upload the `SkyBlock` uniform buffer (sun, sky colors, clouds), shared by the sky, water, and shoreline
   shaders, and the `WaveBlock` uniform buffer (Gerstner waves, phases for this frame, fade origin).
2. Draw into an RGBA16F scene buffer with a depth texture: sky (fullscreen, depth 1), shoreline ridge, the
   Gerstner water grid (per-pixel analytic normals, Fresnel sky reflection, sun specular, horizon fog), the
   lanterns' floats and frames (one opaque instanced draw), additive city-light sprites, the lanterns' paper
   (one alpha-blended instanced draw, sorted back to front, glowing), and debug lines (wave-check markers,
   collision circles).
3. Bloom: a soft-threshold bright pass, then a 5-level downsample/upsample chain.
4. Composite: scene + bloom, then exposure, vignette, ACES tone mapping, sRGB, and dither, into the window.
5. ImGui.
