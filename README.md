# Real-Time Floating Lantern Simulation

CS 655 final project: a sunset ocean with floating paper lanterns, built in C++17 / OpenGL 4.1 core
(particle fire and smoke, Gerstner waves, flow field, ripples). The full spec is in
[`IMPLEMENTATION_PLAN.md`](IMPLEMENTATION_PLAN.md); progress and decisions are logged in [`NOTES.md`](NOTES.md).

**Current state: milestone M1 (sky, shoreline, flat water, HDR pipeline).** A procedural sunset sky
with a cloud band and sun, a dark shoreline ridge on the right with flickering city lights, and a flat water
plane that reflects the sky (Fresnel, horizon fog). Everything renders into an HDR buffer, then goes through
bloom and ACES tone mapping. The ImGui panel controls all of it. The fixed-timestep loop and orbit/fly
camera come from M0.

![M1 reference shot](docs/screenshots/m1.png)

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
| `--help` | Usage |

In screenshot mode each frame advances the simulation by exactly 1/60 s (so output is deterministic) and
vsync is off. At exit the app prints the average frame time, smoothed GPU times for the scene and
post-processing passes, and the draw-call count. Example:

```sh
./build/lanterns --screenshot docs/screenshots/m1.png --frames 300 --camera reference --no-ui
```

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
| Performance | FPS, frame-time graph, GPU time (scene / post), draw calls, sim steps, framebuffer size |
| Scene | time scale, pause, sun height and angle |
| Camera | reference shot / orbit view, orbit vs. fly, FOV, fly speed, look sensitivity |
| Sky | gradient colors and elevations, sun disc / halo / glow, cloud band, coverage, drift, lighting |
| Shoreline | layout (seed, arc, distance, height, light count; rebuilds the mesh), colors, haze, city-light intensity / size / flicker |
| Rendering | exposure, bloom strength / threshold / knee / radius, vignette, deep-water color, Fresnel F0, fog density, sun in reflection, debug grid, vsync, reload shaders, screenshot |

## Layout

```
src/App.*            window, main loop, fixed timestep (1/120 s, ≤ 8 substeps), input
src/Params.h         all tweakable values (one struct per UI section)
src/gfx/             Shader (+ #include, hot reload), Mesh, Framebuffer, GpuTimer, Camera, GL_CHECK, Screenshot
src/render/          Renderer (pass order), Sky, Shoreline (+ city lights), Water, PostProcess (bloom + ACES), DebugGrid
src/ui/DebugUI.*     ImGui panel
shaders/             GLSL 410 core; shared code in shaders/common/ (noise, sky, bloom, tonemap)
external/glad/       generated GL 4.1 core loader
docs/screenshots/    milestone screenshots
```

## Rendering pipeline (so far)

1. Upload the `SkyBlock` uniform buffer (sun, sky colors, clouds), shared by the sky, water, and shoreline shaders.
2. Draw into an RGBA16F scene buffer with a depth texture: sky (fullscreen, depth 1), shoreline ridge, flat
   water (Fresnel sky reflection + horizon fog), then additive city-light sprites.
3. Bloom: a soft-threshold bright pass, then a 5-level downsample/upsample chain.
4. Composite: scene + bloom, then exposure, vignette, ACES tone mapping, sRGB, and dither, into the window.
5. ImGui.
