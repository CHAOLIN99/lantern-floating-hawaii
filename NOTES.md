# Implementation Notes

Running decision log for the floating-lantern project (see `IMPLEMENTATION_PLAN.md`).

## M0 — Project skeleton (2026-11-12)

### What was done
- **Build**: `CMakeLists.txt` with `FetchContent` for GLFW 3.4, GLM 1.0.1 (header-only mode), Dear ImGui 1.91.9b
  (GLFW + OpenGL3 backends, built as a static lib), and `stb_image_write.h` (pinned to stb commit `9600522`).
  Third-party include dirs are `SYSTEM`, so `-Wall -Wextra -Wpedantic` applies only to our code.
  Clean Release build: **0 warnings**. Debug build also clean.
- **GLAD**: generated with glad2 (`--api gl:core=4.1 --extensions GL_EXT_texture_filter_anisotropic`) and
  checked into `external/glad` with a tiny `CMakeLists.txt`. Only the core 4.1 API plus anisotropic filtering
  is exposed, so 4.2+ functions can't be called by accident.
- **App** (`src/App.*`): GLFW window with the exact 4.1 core / forward-compat hints from §3, Retina-correct
  viewport (`glfwGetFramebufferSize` every frame), fixed timestep `dt = 1/120 s` with an accumulator and at most
  8 substeps per frame (backlog is dropped if exceeded), time scale and pause, input handling, F-key actions.
  In M0 the fixed step only advances simulation time; later milestones hook their systems into `App::stepSimulation`.
- **Shader** (`src/gfx/Shader.*`): loads vertex/fragment files relative to `SHADER_DIR`, resolves
  `#include "common/x.glsl"` recursively (each file once per stage, circular includes reported), and inserts
  `#line <n> <file-index>` so compile errors point to the right file and line; the error message lists the
  file-index legend. `ShaderLibrary::reloadAll()` is bound to F5 and to a panel button; a shader that fails to
  compile keeps its previous program. Uniform locations are cached; `bindUniformBlock` is ready for UBOs.
  Verified: an injected error in `common/tonemap.glsl` was reported as `ERROR: 1:11 ... (source numbers: 0=debug_lines.frag 1=common/tonemap.glsl)`.
- **Camera** (`src/gfx/Camera.*`): shared yaw/pitch, orbit mode (target + distance, scroll zooms) and fly mode
  (WASD/QE, Shift boost, scroll changes speed). Switching modes keeps the current view.
  "Reference shot" preset: fly mode at (0, 2.5, 6), yaw 0 (looking −Z), pitch −3°, FOV 50°; values are in
  `Params::Camera` and will be tuned against the photo in M1.
- **Mesh**, **GL_CHECK** (Debug-only `glGetError` macro), **Screenshot** (glReadPixels → flipped PNG).
- **DebugUI** (`src/ui/DebugUI.*`): Performance (smoothed FPS, frame-time graph, sim steps/time, framebuffer vs.
  window size), Scene (time scale, pause), Camera (presets, orbit/fly, FOV, speed, sensitivity), Rendering
  (clear color, grid, vsync, reload shaders, screenshot). Each section has a Reset button that restores the
  section's `Params` defaults.
- **Scene content**: a 100 m debug line grid on y = 0 with colored axes (X red, Z blue, Y green), drawn by
  `debug_lines.vert/.frag`, which also exercises the `#include` path (`common/tonemap.glsl`).
- **Testing flags**: `--screenshot <png> --frames <N>`, `--camera reference|orbit`, plus `--window WxH`.

### Decisions
- **Headless runs**: screenshot mode creates the window with `GLFW_VISIBLE = false` and reads the back buffer
  before the swap; this works on macOS (Metal-backed GL). The image includes the ImGui panel and is at
  framebuffer resolution (2560×1440 for a 1280×720 window on Retina).
- **Deterministic captures**: in screenshot mode each frame advances the sim by exactly 1/60 s regardless of
  wall-clock time, and vsync is turned off so the printed frame time measures actual cost.
- **Color space**: the default framebuffer is not sRGB, so shaders convert with `linearToSrgb()`
  (`shaders/common/tonemap.glsl`) and the clear color is converted on the CPU with the same curve. M1 replaces
  this with the HDR → ACES → sRGB pipeline.
- **Live resize**: macOS blocks `glfwPollEvents` while the window is being drag-resized, so a window-refresh
  callback redraws the frame at the new size during the drag.
- `imgui.ini` writing is disabled (`IniFilename = nullptr`) so the repo stays clean.
- `CMAKE_POLICY_VERSION_MINIMUM` is set to **3.10** (not 3.5): GLFW 3.4 needs ≥ 3.5 under CMake 4, and 3.10
  also silences GLM's "compatibility with CMake < 3.10" deprecation notice.
- `--window WxH` was added beyond the required flags so different framebuffer sizes can be checked from the
  command line.
- The reference photo was copied to `assets/reference/Lantern-floating-Hawaii.jpg` (layout §4); the original
  at the repo root was left in place.

### Deviations
- None from the M0 scope. Files from §4 that later milestones need (`Framebuffer`, `Texture`, sim/fx/render
  classes, other shaders) are not created yet, to avoid stubs.

### Measurements (Apple M4, macOS, Release, hidden window, vsync off)
| Run | Framebuffer | Avg frame time | FPS |
|---|---|---|---|
| `--frames 300` (orbit view) | 2560×1440 | 0.49 ms | ~2030 |
| `--frames 120 --camera reference` | 2560×1440 | 0.50 ms | ~2010 |
| `--frames 30 --window 800x500` | 1600×1000 | 0.42 ms | ~2400 |

With vsync on (interactive default), the app runs at the display refresh rate (≥ 60 FPS).

### Acceptance check (M0)
- `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build` → builds `build/lanterns`, no warnings. ✔
- Window with a 4.1 core context: `[GL] 4.1 Metal - 91.7 | Apple M4 | GLSL 4.10`. ✔
- Cleared window with the ImGui panel showing FPS: see `docs/screenshots/m0.png`. ✔
- 60+ FPS: ~2000 FPS uncapped. ✔
- Retina-correct viewport / resizing: framebuffer is 2× the window size and the scene fills it; different
  window sizes (`--window 800x500`) render correctly; viewport and aspect are re-read every frame, and the
  refresh callback handles live drag-resize. Interactive drag-resize was not exercised from the command line.
- Fixed timestep: 300 frames × 1/60 s → exactly 600 steps of 1/120 s (5.000 s sim time). ✔
- Shader `#include` and reload: include resolution and error mapping verified; F5 reload uses the same
  `Shader::reload()` path as the initial load.
