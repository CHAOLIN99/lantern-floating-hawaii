# Real-Time Floating Lantern Simulation

CS 655 final project: a sunset ocean with floating paper lanterns, built in C++17 / OpenGL 4.1 core
(particle fire and smoke, Gerstner waves, flow field, ripples). The full spec is in
[`IMPLEMENTATION_PLAN.md`](IMPLEMENTATION_PLAN.md); progress and decisions are logged in [`NOTES.md`](NOTES.md).

**Current state: milestone M7 (ripple simulation).**
- **Ripple field**: a 512×512 GPU 2D damped wave equation (ping-pong RG32F) covering 64 m × 64 m that
  follows the camera. Bobbing lanterns leave Gaussian wakes; a left click on the water (or `--splat`
  in screenshot mode) drops a larger ring. Edges absorb; the field re-centers by whole texels without
  seams. The water mesh samples ripple height and normals; lanterns feel a one-frame-late 64×64
  readback for buoyancy. The panel shows the CFL / Courant number and can preview the field.

From M6: planar reflection with vertically stretched distortion (lantern light streaks on the water)
and the 16 nearest flickering point lights. From M5: teardrop candle fire (~5,000 particles) and
per-lantern flicker. From M4: curl-noise current and flow-arrow debug view. From M3: 200 instanced
lanterns with buoyancy, collisions, and recycling. From M2–M0: Gerstner ocean, sunset sky, shoreline,
HDR bloom / ACES, fixed timestep, orbit/fly camera.

| M7 reference shot (after a splat) | Reference photo |
|---|---|
| ![M7 reference shot](docs/screenshots/m7.png) | ![Reference photo](assets/reference/Lantern-floating-Hawaii.jpg) |

![M7 with the Ripples panel (CFL readout)](docs/screenshots/m7_ui.png)

Earlier milestones: [M7 high view](docs/screenshots/m7_high.png), [M6 streaks](docs/screenshots/m6.png),
[M5 fire](docs/screenshots/m5.png), [M4 flow](docs/screenshots/m4.png).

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
./build/lanterns --camera high --splat   # look down; screenshot mode can drop a ring at the target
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
| `--no-ripples` | Start with the ripple height field off |
| `--splat` | Screenshot mode: drop a mouse-sized ripple once (at the orbit target or ahead of a fly camera) |
| `--ripple-check` | Screenshot mode: also drop a splat, then re-center the field and check for seams; exit code 5 on failure |
| `--lights <N>` | Active lantern point lights, 0–16 (default 16) |
| `--wave-check` | Screenshot mode: run the CPU-vs-GPU wave check on the last frame, exit with code 3 if it fails |
| `--flow-check` | Screenshot mode: run the CPU-vs-GPU flow check on the last frame, exit with code 4 if it fails |
| `--help` | Usage |

In screenshot mode each frame advances the simulation by exactly 1/60 s (so output is deterministic) and
vsync is off. At exit the app prints average frame time, GPU times (reflection / scene / post / ripples),
draw calls, and summary lines for reflection, lights, lanterns, flow, spacing, fire, flicker, and ripples
(CFL, splat counts, readback max \|h\|, feed-lanterns).

Examples:

```sh
./build/lanterns --screenshot docs/screenshots/m7.png --frames 150 --camera reference --no-ui --splat
./build/lanterns --screenshot docs/screenshots/m7_ui.png --frames 150 --camera reference --splat
./build/lanterns --screenshot docs/screenshots/m7_high.png --frames 150 --camera high --no-ui --splat
./build/lanterns --screenshot out.png --frames 300 --camera reference --window 640x360 --no-ui --splat --ripple-check
./build/lanterns --screenshot docs/screenshots/m6.png --frames 600 --camera reference --no-ui
./build/lanterns --screenshot out.png --frames 600 --camera reference --window 640x360 --no-ui --no-ripples
```

## Controls

| Input | Action |
|---|---|
| Right mouse drag | Orbit (orbit mode) / look around (fly mode) |
| W A S D + Q / E | Fly forward/left/back/right, down/up (fly mode); hold Shift to go faster |
| Scroll | Zoom (orbit mode) / change fly speed (fly mode) |
| Left click on water | Drop a ripple splat |
| Space | Pause / resume simulation |
| 1 | Jump to the "Reference shot" camera |
| F1 | Show / hide the ImGui panel |
| F5 | Reload all shaders (a failing shader keeps its previous version; errors go to the terminal and panel) |
| F12 | Save a screenshot to `docs/screenshots/` |
| Esc | Quit |

Mouse and keyboard input over the ImGui panel does not move the camera or drop ripples. Orbit/fly can
be switched in the panel's **Camera** section.

### Panel sections

| Section | Controls |
|---|---|
| Performance | FPS, frame-time graph, GPU time (reflection / scene / post / ripples), draw calls, water grid, lanterns, lights, particles, sim steps |
| Ripples | on/off, feed lanterns, show texture; wave speed c, damping, lantern/mouse splat size and strength; field placement (ahead / re-center / fade); **CFL readout** (Courant, max stable c); splat / recenter / readback stats; **Check re-center**; optional field preview |
| Reflection | on/off, resolution, clip, distortion, blur, strength, min Fresnel; target preview |
| Lantern lights | active count 0–16, radius, selection band, intensity, color, height, water specular, light on lanterns |
| Fire | on/off, spawn rate, life, turbulence, buoyancy, colors; readout (alive, culled, timings) |
| Flicker | amplitude, speed, gusts; nearest-lantern plot |
| Scene | time scale, pause, sun, lantern count / seed, Respawn all |
| Flow | drift, swirl, Stokes, arrows, trails, spacing readout, CPU vs GPU check |
| Lantern physics | buoyancy, tilt, drag, collisions, spawning / recycling |
| Lantern look | paper, candle, wood |
| Camera | reference / orbit / high / follow lantern, orbit vs fly, FOV |
| Waves | spectrum, wind, CPU vs GPU check |
| Sky / Shoreline | colors and layout |
| Rendering | exposure, bloom, fog, water grid, wireframe, vsync, reload, screenshot |

Performance and Ripples start open; the other sections start collapsed.

## Layout

```
src/App.*            window, main loop, fixed timestep (1/120 s, ≤ 8 substeps), input, mouse ripples
src/Params.h         all tweakable values (one struct per UI section)
src/gfx/             Shader, Mesh, Framebuffer, GpuTimer, Camera, Screenshot
src/sim/WaveModel.*  Gerstner waves (CPU); twin of shaders/common/waves.glsl
src/sim/Noise.*      3D simplex noise; twin of simplex3 in shaders/common/noise.glsl
src/sim/FlowField.*  curl-noise current + Stokes; twin of shaders/common/flow.glsl
src/sim/RippleSim.*  GPU ripple height field + PBO readback; twin of shaders/common/ripple.glsl
src/sim/LanternSim.* buoyancy (wave + ripple), tilt, drift, yaw, collisions, recycling
src/fx/              ParticleSystem, FireEmitter
src/render/          Renderer, Sky, Shoreline, Water, Lanterns, Particles, PlanarReflection,
                     LightManager, WaveCheck, FlowDebug, PostProcess, …
src/ui/DebugUI.*     ImGui panel
shaders/             GLSL 410 core; common/ holds shared includes
docs/screenshots/    milestone screenshots
```

## Rendering pipeline (so far)

1. Collect the previous frame's ripple readback (one frame late). Run fixed-step sim: flicker →
   lanterns (buoyancy uses wave + ripple heights) → fire particles. Then splat + step the ripple
   field on the GPU.
2. Upload SkyBlock, WaveBlock, LightBlock; prepare lantern instances.
3. Reflection pass (mirrored camera, clip plane, half-res HDR + blur).
4. Main HDR pass: sky → shoreline → water (Gerstner + ripple height/normals, planar reflection,
   sun and lantern specular) → lantern solids → city lights → paper far → fire → paper near →
   debug lines / flow arrows.
5. Bloom → ACES → sRGB into the window.
6. ImGui.
