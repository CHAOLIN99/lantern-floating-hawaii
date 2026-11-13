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

## M1 — Sky, shoreline, flat water, HDR pipeline (2026-11-12)

### What was done
- **Renderer** (`src/render/Renderer.*`): owns the passes and runs them in §8 order (the parts that exist so
  far): sky → shoreline ridge → water → city lights → optional debug grid, all into an **RGBA16F scene FBO
  with a 24-bit depth texture**, then bloom + tone mapping into the default framebuffer, then ImGui (App).
  The FBO and bloom chain are recreated when the framebuffer size changes (Retina-correct, resize-safe).
  Per-frame inputs go through `render::RenderContext`.
- **Sky** (`SkyRenderer`, `shaders/sky.*`, `shaders/common/sky.glsl`): fullscreen triangle at depth 1; the view
  ray comes from the inverse projection and inverse view matrices. All sky parameters are in a std140
  **`SkyBlock` UBO** (binding 0, uploaded once per frame) that every shader including `common/sky.glsl` reads,
  so the sky, the water reflection, and the fog/haze colors always agree. The sky has a
  horizon → peach → dusky blue-grey gradient (dimmer on the side away from the sun), a sun disc with a
  tight halo and a wide glow, and an FBM cloud band (value noise, 5 octaves, projected on a flat layer) with
  dark grey-brown undersides, sun-lit thin edges, and a horizon-lit lower edge. Clouds drift slowly with sim time.
- **Shoreline** (`ShorelineRenderer`, `shaders/shoreline.*`, `shaders/city_lights.*`): a low-poly ridge
  (192 segments × 3 rows: submerged front base, crest, submerged back base) along an arc from azimuth 4° at
  1.7 km to 72° at 0.75 km, on the right side of the reference view. Its height profile is 3 octaves of CPU 1D
  value noise in *angular* height (max 2.4°), with a tapered headland tip on the left. 150 additive point-sprite
  city lights (clusters plus scattered ones, some up the slope, warm with a few white tints) sit just in front
  of the water-facing slope and flicker slightly (`valueNoise1` in the vertex shader). Sprite size scales with
  framebuffer height. Changing any layout value in the UI rebuilds both meshes.
- **Flat water** (`WaterRenderer`, `shaders/water.*`): a camera-centered quad (4 km half-size) at y = 0.
  Schlick Fresnel (F0 = 0.02) blends the deep color (0.01, 0.03, 0.06) with the sky in the mirrored direction,
  and exponential fog (0.00025 /m) blends toward the horizon sky color in the view azimuth, so the water
  fades into the horizon without a seam.
- **Post-processing** (`PostProcess`, `bright_pass.frag`, `blur.frag`, `composite.frag`, `common/bloom.glsl`,
  `common/tonemap.glsl`): 13-tap downsample + soft-knee threshold (threshold 1.0, knee 0.5, input clamp 64) into
  a half-res level, 4 more 13-tap downsamples (5 levels down to 1/32), then 3×3 tent upsamples added back up
  the chain with additive blending. The composite adds bloom × strength / 5 (default 0.6), applies exposure
  and a subtle vignette, then **ACES (Hill's fit)** → sRGB, plus ±0.5 LSB dither against gradient banding.
- **GPU timing** (`gfx/GpuTimer.*`): non-blocking `GL_TIME_ELAPSED` queries (4-deep ring) for the scene and
  post passes. Shown in the Performance panel and printed by `--screenshot` runs together with the draw-call count.
- **Other gfx**: `gfx::Framebuffer` (color + optional depth texture), `gfx::FullscreenTriangle` (attribute-less
  draw with an empty VAO). `Shader::bindUniformBlock` now remembers bindings and re-applies them after a hot
  reload, because relinking resets uniform-block bindings.
- **UI**: Scene gained sun height/angle. New **Sky** and **Shoreline** sections (collapsed by default) expose
  every sky/shore parameter. Rendering has exposure, bloom (strength/threshold/knee/radius), vignette,
  deep-water color, Fresnel F0, fog density, and sun-in-reflection. Performance shows GPU ms and draw calls.
  Every section has a Reset button.
- **CLI**: new `--no-ui` flag starts with the panel hidden, for clean screenshots (F1 still toggles it).
- The M0 debug grid moved from `App` into `render/DebugGridRenderer` and now draws linear color into the HDR
  buffer. It is off by default (Rendering → Show grid).

### Decisions
- **Reference shot retuned to the photo**: camera at (0, 3, 6), pitch −14.5°, FOV 45°. The horizon sits about
  15–19% from the top of the frame, as in the photo, where the water fills most of the image.
- **Sky colors deviate from the plan's example values.** Run through the ACES fit, the plan's horizon color
  (1.6, 0.7, 0.25) at exposure 0.8 comes out pale cream, about sRGB (222, 175, 116). The photo's horizon band is
  about (243, 160, 83). I solved the tone curve backwards (Newton iteration on the same ACES fit) and picked
  horizon (1.9, 0.46, 0.1), sun color (1.0, 0.42, 0.12), cloud underside (0.12, 0.1, 0.1), and exposure 0.8.
  The rendered horizon band now measures about (242, 174, 98).
- **Sun just above the horizon** (elevation 0.8°, azimuth −14°, left of center like the bright area in the
  photo). It stays visible so bloom can be checked on it. Disc intensity is 12, and the mirrored disc in the
  flat water is scaled by 0.5 (`reflectionSunScale`) so the calm mirror doesn't show a second full sun.
- **Cloud band** spans 2°–40° elevation with a 25° upper fade. A short upper fade showed up as a hard arc
  reflected in the near water.
- **Shoreline lights** are point sprites (`GL_PROGRAM_POINT_SIZE`), not instanced quads: at ≥ 700 m they are a
  few pixels wide, and points are the cheapest way to draw them.
- Separate `city_lights.vert/.frag` and `common/bloom.glsl` were added next to the files listed in §4.
  `blur.frag` handles both the bloom downsample and upsample (`uMode`).
- Shader constants that aren't uniforms are `#define`s in `common/*.glsl` (fbm octaves, dither amplitude,
  vignette radii, cloud edge ranges). Filter weights and the ACES-fit coefficients are part of their algorithms.
- No `Texture` class yet: `Framebuffer` owns its textures, and nothing loads image files. It will be added
  when a milestone needs standalone textures.

### Deviations / known limits
- With a perfectly flat mirror, the band of water just below the horizon reflects the bright low sky, so the
  sea's horizon line is softer than in the photo, where waves tilt facets toward the upper, darker sky. This is
  expected for M1's flat plane. Gerstner normals (M2) and the distorted planar reflection (M6) will break it up.
- The shoreline and city lights are not yet reflected in the water (the planar reflection pass comes in M6).
- F5 hot reload with the new UBO-bound shaders was not exercised interactively from the command line. It
  goes through the same `Shader::reload()` path as startup, which now re-applies the block bindings.

### Measurements (Apple M4, macOS, Release, hidden window, vsync off, 2560×1440 framebuffer)
| Run | Avg frame time | FPS | GPU scene | GPU post | Draw calls |
|---|---|---|---|---|---|
| `--frames 300 --camera reference --no-ui` | 4.21 ms | ~238 | 1.37 ms | 1.14 ms | 14 |
| `--frames 300 --camera reference` (with ImGui) | 3.90 ms | ~257 | 1.38 ms | 1.13 ms | 14 (+ ImGui) |
| `--frames 300 --no-ui` (orbit view) | 4.04 ms | ~248 | 1.40 ms | 1.14 ms | 14 |
| `--frames 20 --camera reference --window 800x500` (Debug build, 1600×1000) | 2.21 ms | ~452 | 1.46 ms | 1.02 ms | 14 |

These numbers are at Retina resolution, about 4× the pixels of the 1280×720 target. Post-processing
(1.14 ms) is within its 1.5 ms budget (§13).

### Acceptance check (M1)
- Clean Release build (`--clean-first`) and Debug build: **0 warnings, 0 errors**. The Debug run (where
  `GL_CHECK` is active) reported no GL errors. ✔
- Sunset sky, shoreline silhouette with city lights, flat water reflecting the sky color: see
  `docs/screenshots/m1.png` (panel hidden) and `docs/screenshots/m1_ui.png` (with panel). ✔
- HDR FBO → ACES → screen, with bloom on the sun and city lights: the full-resolution crops show soft bloom
  halos around the 3 px light sprites and the sun disc. ✔
- Reference-shot color layout compared with the photo by sampling a 5×11 grid of pixel averages from both
  images. Horizon band: photo (243, 160, 83) vs. render (242, 174, 98). Cloud deck above: photo
  (80, 67, 65) vs. render (≈ 55, 45, 43) at the corners. Lower water: dark blue in both. Dark shore on the right
  above the horizon line in both. ✔
- `--screenshot ... --frames N` exits with code 0; `--camera reference` selects the reference shot. ✔

## M2 — Gerstner ocean (2026-11-12)

### What was done
- **`sim::WaveModel`** (`src/sim/WaveModel.*`) and **`shaders/common/waves.glsl`** implement the same
  Gerstner sum (§5.1). Each file names its twin at the top, and every GLSL function names the C++ function it
  mirrors (`waveDistanceFade` ↔ `fade`, `gerstnerDisplace` ↔ `displace`, `gerstnerNormal` ↔ `normal`,
  `gerstnerFindRest` ↔ the search in `sample`). The parameters go to the GPU as one std140 **`WaveBlock` UBO**
  (binding 1, `sim::WaveBlock` mirrors it with a `static_assert` on its size), uploaded once per frame by
  `WaterRenderer`.
  - Wave set: `Params::Waves` (count 1–16, default 8; seed; amplitude and wavelength scale; wind direction and
    ±spread; steepness Q; wavelength range 0.6–12 m; amplitude range 0.01–0.12 m; ±15 % wavelength jitter).
    Wavelengths are spaced evenly in log scale, and amplitudes follow the same log curve, so the shortest wave
    gets 0.01 m and the longest 0.12 m. Deep-water dispersion ω = √(g k). The set is regenerated only when a
    parameter changes.
  - Q is lowered automatically when Σ Q k A would exceed 0.9 (the panel shows the sum and whether Q was
    clamped). Default: Σ Q k A = 0.396.
  - `WaveModel::sample(worldXZ, t)` does the 3-step rest-position search from §5.1 and returns height,
    analytic normal, rest position, and the remaining horizontal miss (max seen: 0.5 mm).
  - The normal is the exact cross product of the analytic tangents ∂P/∂z₀ × ∂P/∂x₀, on both sides (no finite
    differences).
- **Water mesh** (`WaterRenderer`): one indexed draw.
  - Inner patch: 256 × 256 cells of 0.25 m (±32 m). The grid center is snapped to the cell size, so these
    vertices stay at fixed world positions while the camera moves (no swimming).
  - Outer rings: the patch's boundary loop (1024 vertices) is reused as ring 0. Each further ring is that loop
    scaled up geometrically, out to the 4 km half-size. Because the rings share the patch's boundary vertices,
    there are no T-junctions or cracks, and no transition morphing is needed. The radial step is 1.5× the
    tangential spacing.
  - Total: 491,009 vertices and 980,992 triangles. Cell size, inner cell count, ring stretch, and half-size
    are in the panel and rebuild the mesh. A wireframe toggle shows the layout.
- **Distance fade** (§5.1 "fade the wave amplitude to 0 with distance"): each wave's amplitude fades out
  between 10 and 20 of *its own* wavelengths from the camera. The 0.6 m waves leave the geometry by 12 m; the
  12 m swell stays until 120 m and is gone by 240 m. The fade is part of the shared wave function, so the CPU
  and GPU heights agree everywhere, not just near the camera.
- **Shading** (`water.frag`, new `common/lighting.glsl`):
  - The normal is evaluated per pixel at the interpolated rest position, so detail is not limited by the mesh.
  - Distant waves stay in the shading (the distance fade applies only to geometry). Waves shorter than about
    3–10 pixel footprints are faded out of the normal to prevent aliasing (`WAVE_AA_START/END`).
  - Schlick Fresnel (F0 = 0.02) blends the deep color and the reflected procedural sky.
  - Sun specular: a sharp Blinn-Phong lobe (power 900) plus a wide glow (power 40), weighted by Fresnel and
    faded out when the sun sets. Facets that reflect below the horizon at grazing angles use the mirrored sky
    direction.
- **Debug check** (`render/WaveCheck.*`, panel "Waves → CPU vs GPU check", CLI `--wave-check`):
  1. Samples 100 random water points in front of the camera (3–60 m, kept on screen) with
     `WaveModel::sample`.
  2. Evaluates the same points on the GPU (`wave_check.frag`: same search and displacement in GLSL, written to
     a 100×1 RGBA32F target and read back) and reports the max height difference.
  3. Measures the **rendered mesh** at each point: the water grid is drawn through the unchanged `water.vert`
     (same grid center and UBO) into a single pixel, with a top-down orthographic projection whose pixel
     center is exactly the point's XZ. The rasterizer returns the mesh's interpolated height there
     (`water_surface.frag`).
  4. Draws a needle with a small cross at each point, re-sampled every frame so it rides the waves. Green
     means within 1 cm, red means outside, yellow means not measured.
  The panel shows PASS/FAIL, both errors, coverage, and the search residual. `--wave-check` prints the same
  line and exits with code 3 if the check fails.
- **`render::DebugLines`**: a dynamic, per-frame line batch (orphaned `GL_STREAM_DRAW`) on the existing
  `debug_lines` shader. Used for the markers now and meant for the flow arrows in M4.
- **UI**: new **Waves** section (open by default) with every wave parameter, a Randomize button, Σ Q k A, a
  table of the generated waves (λ, A, direction, phase speed), and the check. **Rendering** gained the sun
  specular, water-grid, and wireframe controls. Performance shows the water grid size. Scene, Camera, and
  Rendering are now collapsed by default so the check results fit in a 720p window.

### Decisions
- **Phase origin.** The phases are wrapped to [0, 2π) on the CPU in double precision, relative to an origin at
  the camera XZ: θᵢ = kᵢ Dᵢ·(x₀ − O) + [kᵢ Dᵢ·O + φᵢ − ωᵢ t]. The GPU therefore never sees a large ωt or a large
  world coordinate. This only reparametrizes the same wave field: the pattern stays anchored in world space,
  and the origin also serves as the fade center. The CPU uses the same float values it uploads, which is why
  CPU and GLSL heights agree to about 1e-6 m.
- **Why the rendered-mesh check uses one-pixel probes instead of the main depth buffer.** My first version
  read the scene depth at each marker. In the low reference view (3–6° grazing angle) it reported up to 18 cm
  of "error". The causes:
  - One pixel covers up to 0.6 m of water at 60 m, so the pixel center was not where the marker was.
  - About 20 % of the points lie on wave backs hidden behind crests.
  Bilinear depth on the marker's own ray fixed the first problem but not the second. The probe measures the
  same mesh with no occlusion and no pixel-footprint error. It costs 100 small draws, only on the frame the
  check runs.
- **Grid and fade tuning came from the check.** With ring stretch 2 and a 12–24 wavelength fade, the inner
  patch was fine (≤ 4.5 mm), but points past 32 m reached 9–14 mm: tessellation error in the rings, where the
  12–20 m waves were still at full amplitude. That error scales like (stretch × fade distance)², so I chose
  stretch 1.5 and a 10–20 wavelength fade. This costs 27 % more vertices (385 k → 491 k) and brings the max
  down to 5–9 mm.
- **Anti-aliasing the clouds seen in the reflection.** The first renders had pixel-wide "ladder" stripes and
  dashes on the mid-distance water. A test without clouds in the reflection removed them, so they were not
  aliased waves. The cause: near the horizon, a tiny change in the reflected direction moves the cloud-noise
  coordinate a long way. The fixes:
  - `fbm2(p, footprint)` (`common/noise.glsl`) fades each octave to its mean once its cells get smaller than
    2–4 pixels.
  - `skyClouds` takes the footprint from `fwidth(uv)` and widens the band edges by `fwidth(elevation)`.
  - Both derivatives are taken before any branch.
  The background sky is unchanged where it was already resolved; only the reflection, and the sky right at
  the horizon, get filtered.
- `common/lighting.glsl` (listed in §4) now holds `fresnelSchlick` and `sunSpecular`. Its constant
  (`SUN_SET_FADE`) is a `#define`, following the §14 rule.
- The main wave direction travels away from the camera (azimuth 10°), so the Stokes drift in M4 will add to,
  not fight, the drift toward the horizon.

### Deviations / known limits
- The 0.6 m waves get only 2.4 vertices per wavelength in the inner patch. Their geometry is coarse (they
  still make up part of the measured 1–5 mm error near the camera); the per-pixel normals carry their look.
- Geometry beyond 240 m is flat; the far sea's texture comes only from the per-pixel normals. This fits the
  calm horizon in the photo.
- The two scrolling noise "detail normals" from §7.2 are not added yet. Neither are the ripple normal (M7) and
  the planar reflection (M6). The water still reflects the procedural sky directly.
- The M1 limit "the band below the horizon is a flat bright mirror" is resolved: the Gerstner normals break
  it into streaks.
- "No grid swimming" holds by construction (the snapped inner patch) and was checked on still frames. It was
  not checked with a moving camera from the command line, since screenshot mode has a fixed camera. Outer
  ring vertices do shift by one inner cell when the center snaps. There, every remaining wave is ≥ 5 ring
  steps long and the fade varies smoothly with the unsnapped camera position, so nothing visible pops.
- F5 reload of the new shaders was not exercised interactively. They go through the same `Shader::reload()`
  path, which re-applies both UBO bindings.

### Measurements (Apple M4, macOS, Release, hidden window, vsync off)
| Run | Framebuffer | Avg frame time | FPS | GPU scene | GPU post |
|---|---|---|---|---|---|
| `--frames 600 --camera reference --window 640x360 --no-ui` | 1280×720 | 2.66 ms | ~376 | 1.54 ms | 0.11 ms |
| `--frames 600 --camera reference --window 640x360` (with ImGui) | 1280×720 | 2.67 ms | ~375 | 1.48 ms | 0.11 ms |
| `--frames 300 --camera reference --no-ui` | 2560×1440 | 6.13 ms | ~163 | 3.30 ms | 1.13 ms |
| `--frames 300 --no-ui --wave-check` (orbit view) | 2560×1440 | 6.80 ms | ~147 | 3.98 ms | 1.13 ms |

The water costs about 1.9 ms of GPU time at 2560×1440 compared with M1's flat plane (scene 1.37 → 3.30 ms).
At the 1280×720 target the whole frame is 2.7 ms, far below 16.6 ms.

Wave check results (`--wave-check`, 13 runs across the reference and orbit views at sim times 5–83 s; all PASS):
| Quantity | Range over runs |
|---|---|
| CPU vs GLSL height, max | 5.5e-7 – 1.8e-6 m |
| Marker vs rendered mesh, max | 5.1 – 8.6 mm |
| Marker vs rendered mesh, mean | 1.5 – 1.9 mm |
| Search residual, max | 0.05 – 0.5 mm |

### Acceptance check (M2)
- Clean Release build (`--clean-first`) and Debug build: **0 warnings, 0 errors**. The Debug run (with
  `GL_CHECK` active) reported no GL errors, and the check passed there too. ✔
- `WaveModel` on the CPU and `waves.glsl` on the GPU share their parameters through the `WaveBlock` UBO;
  camera-centered snapped grid with distance fade. ✔
- Analytic normals, Fresnel, sun specular: see `docs/screenshots/m2.png`. ✔
- Debug check: the "Check 100 points" button (or `--wave-check`) draws markers and shows the errors. The
  rendered mesh is within 1 cm at every point (max 8.6 mm over 13 runs, 1,300 points), and the CPU vs GLSL
  wave function agrees to 2e-6 m. See `docs/screenshots/m2_check.png`. ✔
- Gently rolling waves: the reference shot shows soft swells broken into wavy sky reflections with a sun
  glitter path. Default Σ Q k A = 0.40, max amplitude 0.12 m. ✔
- No visible grid swimming: by construction (snapped inner patch, see the limits above). ✔
- 60+ FPS: ~376 FPS at 1280×720, ~163 FPS at 2560×1440. ✔
- `--screenshot ... --frames N` exits with code 0; `--camera reference` selects the reference shot. ✔
