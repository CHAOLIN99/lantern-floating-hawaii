# Development

How to build, run and test the renderer (desktop and WebAssembly) and the website. For what the
project is and how to use the site, see the [README](../README.md). The full spec is
[`docs/history/IMPLEMENTATION_PLAN.md`](history/IMPLEMENTATION_PLAN.md); decisions and progress are in
[`docs/history/NOTES.md`](history/NOTES.md).

## Desktop build

Requirements:

- macOS on Apple Silicon (OpenGL 4.1 core), Apple clang, CMake ≥ 3.20 (tested with 4.2), Ninja.
- Internet access on the first configure: GLFW 3.4, GLM 1.0.1, Dear ImGui 1.91.9b, and
  `stb_image_write.h` are downloaded with `FetchContent`. GLAD (GL 4.1 core) is checked in under
  `external/glad`.
- Optional: `ffmpeg` on `PATH` to record the demo with `--demo` (Homebrew: `brew install ffmpeg`).

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

### Run

```sh
./build/lanterns                      # interactive, orbit camera
./build/lanterns --camera reference   # start at the "Reference shot" camera
./build/lanterns --camera high --splat   # look down; screenshot mode can drop a ring at the target
./build/lanterns --camera lantern     # follow one lantern up close (flame + smoke)
./build/lanterns --demo docs/demo.mp4 --window 640x360   # record the 75 s demo (needs ffmpeg)
```

Shaders are loaded at runtime from `shaders/` (absolute path baked in by CMake), so the binary can be
started from any directory and shaders can be edited live (press F5).

Performance with 200 lanterns on an Apple M4 (Release, vsync off, measured 2026-11-30): about 87 FPS
with a 640×360 window (1280×720 framebuffer) and about 38 FPS with a 1280×720 window (2560×1440
Retina framebuffer).

### Test

```sh
ctest --test-dir build --output-on-failure
```

The tests run the app's own checks (they need a GPU and a window session): the wave and flow checks
compare the GPU result with the independent CPU model, the ripple check re-centers the field and
looks for seams, and the `cli_rejects_*` tests confirm invalid command lines are rejected. The
`param_schema` test needs no GPU: it checks the parameter table (unique ids, every default inside
its range) and that writes through it are refused rather than clamped.

The `ui_controls` test (`--ui-test`, a few minutes) drives the toolbar and panel like a user. It
opens every tab, section and tree node, then clicks, drags or types into each control through
ImGui's input queue. It reports whether each control changed a setting (or raised a panel action)
and whether the paused picture changed. `PASS*` marks a setting that changed but left this view the
same: physics, spawning and flow settings only show once time runs. A control that does nothing, or
two controls that share an ImGui ID, fail the test. It drives ImGui directly, so it doesn't cover
the OS mouse reaching GLFW.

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

In screenshot mode each frame advances the simulation by exactly 1/60 s (so output is deterministic)
and vsync is off. Demo mode uses 1/30 s per frame. At exit the app prints average frame time, GPU
times, draw calls, and summary lines for LOD, fire, smoke, reflection, lights, lanterns, flow,
spacing, flicker, and ripples.

Invalid values and options that would have no effect are rejected with exit code 2: for example
`--lights 17`, `--wave-check` without `--screenshot`, or `--demo` together with `--screenshot`.

```sh
./build/lanterns --screenshot docs/screenshots/m9.png --frames 600 --camera reference --window 640x360 --no-ui
./build/lanterns --screenshot out.png --frames 600 --camera reference --window 640x360 --no-ui --no-smoke
```

### Desktop controls

The live-render controls in the README apply, plus:

| Input | Action |
|---|---|
| F1 | Open / close the settings panel (same as the toolbar's **Settings** button) |
| F5 | Reload all shaders (a failing shader keeps its previous version; errors go to the terminal and panel) |
| F12 | Save a screenshot to `docs/screenshots/` |
| Esc | Quit |

Mouse and keyboard input over the toolbar or panel does not move the camera or drop ripples.

A thin toolbar along the top of the window holds what is used most: **Settings** (opens the panel,
closed at startup); **Reference / Orbit / High / Follow** cameras; **Pause / Capture / Reload**
(pause, screenshot with the UI, reload shaders) and the frame rate; and **Show** toggles for flow
arrows, trails, collision circles, wireframe water, grid, reflection, fire and smoke (a lit button
is on).

The panel's settings are listed, with ids, ranges and formats, in the parameter schema
(`src/ui/ParamSchema.cpp`); the website's settings panel is built from the same table. Only the
ImGui panel has the readouts: the Performance section (FPS, frame-time graph, per-pass GPU times,
draw calls, LOD and particle counts), the fire, flow-spacing and ripple readouts, the nearest-lantern
flicker plot and the CPU-vs-GPU checks.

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
  swap. Shaders stay `#version 410 core` on disk; at load time only the version line is replaced
  with `#version 300 es` plus the precision declarations GLSL ES requires (and the clip-distance
  extension where a vertex shader writes `gl_ClipDistance`).
- **Required WebGL 2 extension:** `EXT_color_buffer_float` (float render targets). Without it the app
  stops with a message naming it instead of drawing something wrong. The 32-bit float targets are
  only read with `texelFetch` or `glReadPixels` and never blended into, so `OES_texture_float_linear`
  and `EXT_float_blend` are not needed.
- **Used when present, emulated otherwise** (Firefox, Safari and some GPUs lack them):
  `WEBGL_clip_cull_distance`, else the vertex shader passes the clip distance to the fragment shader,
  which discards the clipped pixels; `EXT_depth_clamp`, else `far_water.vert` puts its vertices at
  infinity on the far plane (`NO_DEPTH_CLAMP`). Both are in `gfx::adaptShaderSource`. Desktop never
  uses either fallback. To try them in Chrome, hide the extensions from the page first, for example
  by wrapping `WebGL2RenderingContext.prototype.getExtension` in the console on another page and
  then opening the live render.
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
  `Module._lanterns_resume()`. `Module._lanterns_set_ui_top_inset(px)` tells the app how much of
  the canvas top the page covers, and the ImGui toolbar and panel start below that. Keys the app
  receives are kept from the browser, except Tab, so keyboard users can leave the canvas. The window
  has no title on the web, so the page keeps its own.
- **Settings from the page** (same file): `lanterns_get_schema`, `lanterns_get_values`,
  `lanterns_set_number`, `lanterns_set_color`, `lanterns_reset_section` and `lanterns_action`
  (camera presets, camera mode, respawn), called through `Module.ccall`. They go through the
  parameter schema (`src/ui/ParamSchema.*`), so both panels offer the same settings with the same
  ranges. A value outside its range is refused with a status code and a message. A value that would
  break an ordering rule (`fire.lifeMax`, `fire.upSpeedMax`, `fire.stop2`, `smoke.lifeMax`,
  `smoke.size1`, `flicker.gustIntervalMax`) is accepted and the dependent field follows the rule, as
  in the ImGui panel; read the values back to see the result.

## The website (`web/`)

A static React + TypeScript site (Vite, `HashRouter`; Node 24 and npm, dependencies pinned in
`web/package-lock.json`). The live page runs the WebAssembly renderer above, unchanged, in a canvas
that follows its container (`--canvas-container`), with `--no-ui`; the module loads once per visit.
The Journey text is `web/src/content/journey.json` and the References text is
`web/src/content/references.json`, both drawn from the project docs and commit history.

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
- Favicon: the red paper lantern from [Twemoji](https://github.com/twitter/twemoji) v14.0.2 by Twitter, Inc and other contributors, licensed [CC-BY 4.0](https://creativecommons.org/licenses/by/4.0/). Files: `web/public/favicon.svg` (unchanged Twemoji `1f3ee.svg`), `web/public/favicon-32x32.png` and `web/public/apple-touch-icon.png` (rendered from it with `sips -s format png -z …`).

### Journey captures

`scripts/capture-journey.sh` reads the chapter list in `web/src/content/journey.json` and, for each
commit named there, builds that commit from `git archive` in its own directory outside this repo.
It renders with that commit's own binary: the `reference` camera always, and `lantern` and `high`
only when that commit's usage accepts them. The flags are `--window 1280x720 --frames 240
--screenshot`, plus `--no-ui` when the commit's usage lists it. Lantern count and seed are left at
the commit's defaults.

```sh
JOURNEY_WORK=/path/to/work bash scripts/capture-journey.sh   # work directory for builds and PNGs
bash scripts/capture-journey.sh --only ed614cf               # recapture one commit
```

PNG originals stay in the work directory and are not committed. On a Retina Mac a 1280×720 window
is a 2560×1440 framebuffer, and that is the PNG. The site copies are WebP (`cwebp -q 85 -resize
1280 720`) at `web/public/journey/<shorthash>-<view>.webp`, with metadata in
`web/public/journey/captures.json`. Rendering opens a window and needs the GPU, so this cannot run
in CI.

## Source layout

```
src/App.*            window, main loop, fixed timestep (1/120 s, ≤ 8 substeps), input, mouse ripples
src/DemoDirector.*   scripted demo camera / params / splats → ffmpeg
src/Params.h         all tweakable values (one struct per UI section)
src/gfx/             Shader, Mesh, Framebuffer, GpuTimer, Camera, Screenshot
src/gfx/GLPlatform.* desktop OpenGL 4.1 vs WebGL 2 differences (extensions, GLSL ES dialect)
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
src/platform/PageHooks.* web build: exit notice, pause/resume, canvas sizing, Tab, settings calls (no-ops on desktop)
src/platform/web/    web build only: GLAD stand-in header, test page shell
shaders/             GLSL 410 core; common/ holds shared includes
web/                 static React + TypeScript site (live render, journey, references)
tests/               checks that need no GPU (parameter schema)
scripts/capture-journey.sh   build historical commits and write the journey stills
docs/report.md       final report
docs/demo.mp4        75 s demo video (not tracked; published in the v1.0 release)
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
