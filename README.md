# Lantern Floating Hawaiʻi

CS 655 final project: a sunset ocean with floating paper lanterns, built in C++17 / OpenGL 4.1 core
(particle fire and smoke, Gerstner waves, flow field, ripples). The full spec is in
[`IMPLEMENTATION_PLAN.md`](IMPLEMENTATION_PLAN.md); progress and decisions are logged in [`NOTES.md`](NOTES.md).

- Report: [`docs/report.md`](docs/report.md)
- Demo video: [`docs/demo.mp4`](docs/demo.mp4) (75 s; reference shot, fly-over, ripple clicks, UI
  parameter sweeps, flow-arrow debug view)
- Performance with 200 lanterns on an Apple M4 (Release, vsync off, measured 2026-11-30): about 87 FPS
  with a 640×360 window (1280×720 framebuffer) and about 38 FPS with a 1280×720 window (2560×1440
  Retina framebuffer).

Features: smoke + LOD, GPU ripples (iWave), planar reflection streaks, 16 point lights, candle fire,
flicker, curl-noise flow, floating lanterns, Gerstner ocean, sunset sky, HDR bloom / ACES.

| Reference shot | Reference photo |
|---|---|
| ![Reference shot](docs/screenshots/m9.png) | ![Reference photo](assets/reference/Lantern-floating-Hawaii.jpg) |

Earlier: [M8](docs/screenshots/m8.png), [M7 ripples](docs/screenshots/m7.png),
[M6 streaks](docs/screenshots/m6.png), [M5 fire](docs/screenshots/m5.png).

## The story behind the scene

The scene is modeled on **Shinnyo Lantern Floating Hawaiʻi**, held each Memorial Day at Ala Moana
Beach in Honolulu. Its Hawaiian name is *Ka Lei Moana*, and its theme is "Many Rivers, One Ocean."
The summary below is paraphrased from the organizers' page,
[The Ceremony](https://lanternfloatinghawaii.com/the-ceremony/).

- **Origins.** In 1970 the founder of Shinnyo-en, a Japanese Buddhist order, visited Hawaiʻi. After
  seeing the National Memorial Cemetery of the Pacific at Punchbowl and the USS Arizona Memorial, he
  wished for a lantern floating where people could share their hopes for peace. His successor, Her
  Holiness Shinso Ito, held the first ceremony on Memorial Day 1999. She was moved by the early
  Memorial Day story of Southern women who decorated the graves of soldiers from both sides of the
  Civil War. The first three ceremonies were at Keʻehi Lagoon. In 2002 it moved to Ala Moana Beach.
  From 2020 to 2022 it was broadcast instead of held on the beach. It returned in 2023 and marked its
  25th year in 2024.
- **Meaning.** Each candle-lit lantern carries remembrance, love and gratitude. People float them
  for loved ones who have died, hoping for their peace and happiness, and for courage and hope for
  the living. Six large Guiding Lanterns carry prayers on behalf of everyone. These are for all
  spirits, including victims of war, water accidents, disasters, famine and disease. The gratitude
  extends to all life, including endangered and extinct plants and animals. The ceremony is open to
  people of every faith and background. Its hope is that each person's quiet moment of reflection
  grows into shared harmony and aloha.
- **The ceremony.** It opens with the pū (conch shell). Taiko drumming, Hawaiian oli (chant) and
  hula follow, then the Guiding Lanterns are presented and adorned with lei. After a blessing come
  offerings of food and water, shōmyō (Buddhist chant), and the strewing of flowers. A bell then
  signals the floating of the lanterns, and the evening closes with "Hawaiʻi Aloha."

The lanterns in this project follow the ones floated there. Each is a paper box glowing from a
candle inside, wrapped around a hidden frame and tied at the base with twine. It sits on a wooden
board heaped with flowers. Every detail is built in code from geometry and shader noise, with no
image textures. Unlike the real lanterns, ours carry no handwritten messages.

## Requirements

- macOS on Apple Silicon (OpenGL 4.1 core), Apple clang, CMake ≥ 3.20 (tested with 4.2), Ninja.
- Internet access on the first configure: GLFW 3.4, GLM 1.0.1, Dear ImGui 1.91.9b, and
  `stb_image_write.h` are downloaded with `FetchContent`. GLAD (GL 4.1 core) is checked in under `external/glad`.
- Optional: `ffmpeg` on `PATH` to record the demo with `--demo` (Homebrew: `brew install ffmpeg`).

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
./build/lanterns --camera lantern     # follow one lantern up close (flame + smoke)
./build/lanterns --demo docs/demo.mp4 --window 640x360   # record the 75 s demo (needs ffmpeg)
```

## Web build (WebAssembly + WebGL 2)

The same C++ and shaders also build for the browser with Emscripten (tested with 7.0.3, installed in
`~/emsdk`). The native build above is unaffected.

```sh
source ~/emsdk/emsdk_env.sh
emcmake cmake -S . -B build-web -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-web
python3 -m http.server 8765 --directory build-web   # then open http://localhost:8765/lanterns.html
```

`build-web/lanterns.html` is a bare test page (`src/platform/web/shell.html`). Command-line options
go in the URL, for example `lanterns.html?args=--camera%20reference%20--window%20640x360`, and
screenshot mode works too: `--screenshot /out/web.png` writes into Emscripten's in-memory file
system, which the page exposes as `FS`.

How the port differs from the desktop build:

- **GL:** `src/platform/web/glad/gl.h` stands in for GLAD, and `src/gfx/GLPlatform.*` holds the GL
  calls that differ; `App.cpp` branches on `gfx::kWebGL` for the main loop, window hints and buffer
  swap. Shaders stay `#version 410 core` on disk; at load time only the version
  line is replaced with `#version 300 es` plus the precision declarations GLSL ES requires (and the
  clip-distance extension where a vertex shader writes `gl_ClipDistance`).
- **Required WebGL 2 extensions:** `EXT_color_buffer_float`, `EXT_float_blend`,
  `OES_texture_float_linear`, `WEBGL_clip_cull_distance` and `EXT_depth_clamp`. Without one of them
  the app stops with a message naming it instead of drawing something wrong.
- **Optional:** GPU timers (`EXT_disjoint_timer_query_webgl2`; the panel shows "n/a" without them),
  anisotropic filtering, and the wireframe view (`WEBGL_polygon_mode`).
- **Loop and readback:** the browser drives `App::frame()` once per animation frame. The ripple
  readback never blocks (WebGL 2 has no client-side wait), so a capture run may feed lanterns a
  frame later than native. When a run stops (for example after `--screenshot`), the page logs
  `[Exit] code N` in place of a process exit code.
- Shaders and the UI font are packed into `lanterns.data`; F5 reloads that packed copy, not the
  files on disk. Esc does nothing (a page has nothing to quit to).
- **Page hooks** (`src/platform/PageHooks.*`, no-ops on desktop): the page gets
  `Module.onLanternsExit(code)` when the app stops (a rejected command line, a failed start, or the
  end of a capture run), and can pause and resume the main loop with `Module._lanterns_pause()` /
  `Module._lanterns_resume()`. `Module._lanterns_set_ui_top_inset(px)` tells the app how much of the
  canvas top the page covers, and the ImGui toolbar and panel start below that. Keys the app receives are kept from the browser, except Tab, so
  keyboard users can leave the canvas. The window has no title on the web, so the page keeps its own.
- **Settings from the page** (same file): `lanterns_get_schema`, `lanterns_get_values`,
  `lanterns_set_number`, `lanterns_set_color`, `lanterns_reset_section` and `lanterns_action`
  (camera presets, camera mode, respawn), called through `Module.ccall`. They go through the
  parameter schema (`src/ui/ParamSchema.*`), the same table the ImGui panel draws its controls
  from, so both panels offer the same settings with the same ranges. A value outside its range is
  refused with a status code and a message. A value that would break an ordering rule
  (`fire.lifeMax`, `fire.upSpeedMax`, `fire.stop2`, `smoke.lifeMax`, `smoke.size1`,
  `flicker.gustIntervalMax`) is accepted and the dependent field follows the rule, as in the ImGui
  panel; read the values back to see the result.

### The website (`web/`)

A static React + TypeScript site (Vite, `HashRouter`) with three pages: the live render, the journey
and the references. The live page runs the WebAssembly renderer above, unchanged, in a canvas that
follows its container (`--canvas-container`); the module loads once per visit, and leaving the page
pauses its loop. Hiding the browser tab pauses it too, and showing the tab again resumes it only
on the live page. If the live render cannot run, that page shows a still from the desktop build
(commit `228c95a`, reference camera, frame 240) and links to the journey; the still is not the live
render. On the live page the header is see-through and floats over the top of the scene. Beside the
scene (below it on narrow screens), the page's own settings panel is built from the renderer's
parameter schema: the toolbar's camera presets, pause and view switches, then every panel setting
by tab and section, each with a slider and an exact-value field. The renderer runs with `--no-ui`
there; F1 still shows its ImGui panel, which also has the readouts and the CPU-vs-GPU checks the
page panel leaves out. Node 24 and npm; the dependencies are pinned in `web/package-lock.json`.

The references page lists the published ocean sources and the techniques the renderer uses.
That text is [`web/src/content/references.json`](web/src/content/references.json), drawn from the project docs.

```sh
# after building build-web as above
cd web
npm ci
npm run sync-renderer   # copies build-web/lanterns.{js,wasm,data} to public/renderer/ (git-ignored)
npm run dev             # or: npm run build, then serve web/dist
```

`.github/workflows/pages.yml` builds the renderer with Emscripten 7.0.3 and the site on every pull
request, and on a push to `master` publishes `web/dist` to GitHub Pages (Pages must be enabled with
"GitHub Actions" as its source). The site's UI uses the four palette colors in
`web/src/styles.css`, plus one deep shade mixed from the palette blue for the header and canvas
frame; the scene keeps its own colors.

#### Journey captures

`scripts/capture-journey.sh` reads the chapter list in `web/src/content/journey.json` and, for each
commit named there, builds that commit from `git archive` in its own directory outside this repo.
It renders that commit's own binary: the `reference` camera always, and `lantern` and `high` only
when that commit's usage accepts them. The flags are `--window 1280x720 --frames 240 --screenshot`,
plus `--no-ui` when the commit's usage lists it. Lantern count and seed are left at the commit's
defaults.

```sh
bash scripts/capture-journey.sh
JOURNEY_WORK=/path/to/work bash scripts/capture-journey.sh   # optional work directory
bash scripts/capture-journey.sh --only ed614cf               # optional, one commit
```

The default work directory is `/private/tmp/claude-501/s/124062243149/scratchpad/journey-work`.
PNG originals stay there and are not committed. On this Retina machine a 1280×720 window is a
2560×1440 framebuffer, and that is the PNG. The site copies are WebP (`cwebp -q 85 -resize 1280 720`)
at `web/public/journey/<shorthash>-<view>.webp`, plus `web/public/journey/captures.json`. Those WebP
files and `captures.json` are part of the site.

Rendering opens a window and needs the GPU, so this cannot run in CI.

## Test

```sh
ctest --test-dir build --output-on-failure
```

The tests run the app's own checks (they need a GPU and a window session): the wave and flow checks
compare the GPU result with the independent CPU model, the ripple check re-centers the field and
looks for seams, and the `cli_rejects_*` tests confirm invalid command lines are rejected. The
`param_schema` test needs no GPU: it checks the parameter table (unique ids, every default inside
its range) and that writes through it are refused rather than clamped.

The `ui_controls` test (`--ui-test`, a few minutes) drives the toolbar and panel like a user. It opens every tab,
section and tree node, then clicks, drags or types into each control through ImGui's input queue. It
reports whether each control changed a setting (or raised a panel action) and whether the paused
picture changed. `PASS*` marks a setting that changed but left this view the same: physics, spawning
and flow settings only show once time runs. A control that does nothing, or two controls that share
an ImGui ID, fail the test. It drives ImGui directly, so it doesn't cover the OS mouse reaching GLFW.

Shaders are loaded at runtime from `shaders/` (absolute path baked in by CMake), so the binary can be
started from any directory and shaders can be edited live (press F5).

### Command-line options

| Option | Meaning |
|---|---|
| `--screenshot <file.png>` | Hidden window: render `--frames` frames, save the last one as PNG, exit with code 0 |
| `--demo <file.mp4>` | Hidden window: record the scripted 75 s demo via ffmpeg, then exit (non-zero if ffmpeg fails; the path may not contain `"`, `$`, `` ` `` or `\`) |
| `--series <prefix>` | Hidden window: save `<prefix>_t0.png`, `_t01.png`, … at the `--series-times` (names use 0.1 s steps) |
| `--series-times <list>` | Comma-separated sim seconds for `--series` (default `0,0.1,0.2,0.5`) |
| `--frames <N>` | Frames to render with `--screenshot` / `--series` (default 60) |
| `--camera reference\|orbit\|high\|lantern` | Start camera (default `orbit`; `high` looks down on the water ahead; `lantern` follows a nearby lantern from 1.4 m) |
| `--window <W>x<H>` | Window size in screen points (default `1280x720`; the framebuffer is 2× on Retina) |
| `--no-ui` | Start with the toolbar and panel hidden (F1 brings them back) |
| `--ui-test` | Hidden window: click, drag and type into every panel control, print what each one changed, exit with code 1 if one does nothing |
| `--lanterns <N>` | Number of lanterns, 1–2000 (default 200) |
| `--seed <N>` | Lantern seed (placement, sizes, lifespans) |
| `--flow-arrows` | Start with the flow-arrow debug view on |
| `--trails` | Start with lantern trails on |
| `--no-fire` | Start with the fire particles off (the paper glow still flickers) |
| `--no-smoke` | Start with the smoke wisps off |
| `--no-reflection` | Start with the planar reflection off (the water reflects only the sky) |
| `--no-ripples` | Start with the ripple height field off |
| `--splat` | Screenshot mode: drop a mouse-sized ripple once (at the orbit target or ahead of a fly camera) |
| `--ripple-check` | Screenshot mode: also drop a splat, then re-center the field and check for seams; exit code 5 on failure |
| `--lights <N>` | Active lantern point lights, 0–16 (default 16) |
| `--canvas-container <sel>` | Web build only (rejected on desktop): the canvas follows the size of the page element matching CSS selector `<sel>` |
| `--wave-check` | Screenshot mode: run the CPU-vs-GPU wave check on the last frame, exit with code 3 if it fails |
| `--flow-check` | Screenshot mode: run the CPU-vs-GPU flow check on the last frame, exit with code 4 if it fails |
| `--help` | Usage |

In screenshot mode each frame advances the simulation by exactly 1/60 s (so output is deterministic) and
vsync is off. Demo mode uses 1/30 s per frame. At exit the app prints average frame time, GPU times,
draw calls, and summary lines for LOD, fire, smoke, reflection, lights, lanterns, flow, spacing,
flicker, and ripples.

Invalid values and options that would have no effect are rejected with exit code 2: for example
`--lights 17`, `--wave-check` without `--screenshot`, or `--demo` together with `--screenshot`.

Examples:

```sh
./build/lanterns --screenshot docs/screenshots/m9.png --frames 600 --camera reference --window 640x360 --no-ui
./build/lanterns --demo docs/demo.mp4 --window 640x360
./build/lanterns --screenshot out.png --frames 600 --camera reference --window 640x360 --no-ui --no-smoke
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
| F1 | Open / close the settings panel (same as the toolbar's **Settings** button) |
| F5 | Reload all shaders (a failing shader keeps its previous version; errors go to the terminal and panel) |
| F12 | Save a screenshot to `docs/screenshots/` |
| Esc | Quit |

Mouse and keyboard input over the toolbar or panel does not move the camera or drop ripples. Orbit/fly
can be switched in the panel's **Camera** section.

### Toolbar

A thin bar along the top of the window holds what is used most, one click each:

- **Settings** opens or closes the full panel below it (closed at startup).
- **Reference / Orbit / High / Follow** switch the camera.
- **Pause / Capture / Reload** pause the simulation, save a screenshot (toolbar and panel included), and
  reload the shaders (the button's tooltip shows the last reload's result); then the frame rate.
- **Show** toggles debug views and effects on and off: flow arrows, trails, collision circles, wireframe
  water, grid, reflection, fire and smoke. A lit button is on.

### Panel sections

| Section | Controls |
|---|---|
| Performance | FPS, frame-time graph, GPU time (reflection / scene / post / ripples), draw calls, LOD counts, particles (fire / smoke / glow), sim steps |
| LOD | near/mid counts, blend time, mid spawn rate / sprite scale, far glow size/intensity/color |
| Fire | on/off, spawn rate (near), life, turbulence, buoyancy, halo size / intensity, colors; readout (alive, culled, timings) |
| Smoke | on/off, spawn rate, life, rise, wind, size, max alpha, color |
| Flicker | amplitude, speed, gusts; nearest-lantern plot |
| Ripples | on/off, feed lanterns, wave speed c, damping, splats, CFL readout, re-center check |
| Reflection | on/off, resolution, clip, distortion, blur, strength, min Fresnel |
| Lantern lights | active count 0–16, radius, selection band, intensity, color, height, water specular |
| Scene | sun, lantern count / seed, Respawn all (time scale is in the panel's header) |
| Flow | drift, swirl, Stokes, arrows, trails, spacing readout, CPU vs GPU check |
| Lantern physics | buoyancy, tilt, drag, collisions, spawning / recycling |
| Lantern look | paper, flame window / bloom, candle, wood grain / wetness, cord, flower colors |
| Camera | orbit vs fly, FOV, fly speed, look sensitivity, position readout |
| Waves | spectrum, wind, CPU vs GPU check |
| Sky / Shoreline | colors and layout |
| Rendering | exposure, bloom, fog, water shading, water grid, wireframe, grid, vsync |

Performance, LOD, Fire, and Smoke start open; the other sections start collapsed.

## Layout

```
src/App.*            window, main loop, fixed timestep (1/120 s, ≤ 8 substeps), input, mouse ripples
src/DemoDirector.*   scripted demo camera / params / splats → ffmpeg
src/Params.h         all tweakable values (one struct per UI section)
src/gfx/             Shader, Mesh, Framebuffer, GpuTimer, Camera, Screenshot
src/sim/WaveModel.*  Gerstner waves (CPU); twin of shaders/common/waves.glsl
src/sim/Noise.*      3D simplex noise; twin of simplex3 in shaders/common/noise.glsl
src/sim/FlowField.*  curl-noise current + Stokes; twin of shaders/common/flow.glsl
src/sim/RippleSim.*  GPU ripple height field + PBO readback; twin of shaders/common/ripple.glsl
src/sim/LanternSim.* buoyancy (wave + ripple), tilt, drift, yaw, collisions, recycling
src/fx/              ParticleSystem, LodManager, FireEmitter, SmokeEmitter
src/render/          Renderer, Sky, Shoreline, Water, Lanterns, Particles, PlanarReflection,
                     LightManager, WaveCheck, FlowDebug, PostProcess, …
src/ui/DebugUI.*     ImGui panel
src/ui/ParamSchema.* every panel setting: id, section, label, range, format (ImGui and web panels)
src/gfx/GLPlatform.* desktop OpenGL 4.1 vs WebGL 2 differences (extensions, GLSL ES dialect)
src/platform/PageHooks.* web build: exit notice, pause/resume, canvas sizing, Tab, settings calls (no-ops on desktop)
src/platform/web/    web build only: GLAD stand-in header, test page shell
shaders/             GLSL 410 core; common/ holds shared includes
web/                 static React + TypeScript site (live render, journey, references)
tests/               checks that need no GPU (parameter schema)
scripts/capture-journey.sh   build historical commits and write the journey stills
docs/report.md       final report
docs/demo.mp4        75 s demo video
docs/screenshots/    milestone screenshots
```

## Rendering pipeline

1. Collect the previous frame's ripple readback (one frame late). Run fixed-step sim: LOD blend →
   flicker → lanterns → fire → smoke. Then splat + step the ripple field on the GPU.
2. Upload SkyBlock, WaveBlock, LightBlock; prepare lantern and particle instances.
3. Reflection pass (mirrored camera, clip plane, half-res HDR + blur; includes far glow).
4. Main HDR pass: sky → shoreline → water → lantern solids → city lights → paper far → fire →
   far glow → paper near → smoke → debug lines / flow arrows.
5. Bloom → ACES → sRGB into the window.
6. ImGui.
