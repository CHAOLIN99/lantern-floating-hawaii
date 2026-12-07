# Implementation Notes

Running decision log for the floating-lantern project (see `IMPLEMENTATION_PLAN.md`).

Intermediate milestone screenshots cited below were removed from `docs/screenshots/` to keep the
repo small; they remain in git history (`git log --diff-filter=D -- docs/screenshots`).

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

## M3 — Lanterns float, no fire yet (2026-11-12)

### What was done
- **`sim::LanternSim`** (`src/sim/LanternSim.*`) runs inside the fixed 1/120 s step. Per lantern it keeps
  the §5.4 state (position, XZ and vertical velocity, tilt orientation quaternion, angular velocity, yaw,
  size, seed, age, life, fade). The steps follow §5.4 in order:
  1. **Buoyancy**: the float's 4 corners (1.3 × size wide, rotated by the yaw) are sampled with
     `WaveModel::height`, the same search and wave function the GPU mesh uses. The target is the mean
     corner height minus the draft (half of the 0.06 × size float). The spring-damper uses k = 40 and damping
     ratio 0.7 (c = 2√k · 0.7), integrated with semi-implicit Euler.
  2. **Tilt**: the least-squares plane through the 4 corners gives the surface normal. The tilt is a
     horizontal rotation vector (axis × angle), driven toward the normal by a spring-damper (k = 40,
     ratio 0.7). The target is scaled by min(0.25 m / size, 1) so bigger floats tilt less, and both the
     target and the state are limited to 20°. The quaternion is built from the rotation vector.
  3. **Drift**: `velXZ += (u − velXZ) · drag · dt` with drag 1.5 /s. Here u is the constant current (new
     `Params::Flow`: 0.15 m/s, direction 0° = straight away from the reference camera) plus a per-lantern
     wander of 0.03 m/s (two seeded sines at about 0.03 Hz).
  4. **Collisions**: **`sim::SpatialHash`** (`src/sim/SpatialHash.*`) hashes 1 m cells into a
     power-of-two bucket table and fills it with a counting sort. It allocates nothing once its arrays have
     grown. Queries visit the 3×3 cells around a point and skip duplicate buckets. Each overlapping pair is
     pushed apart by half the overlap each, and the approaching part of the relative velocity is cancelled
     with restitution 0.1. Default 3 iterations; the cell grows if the largest contact distance needs it.
  5. **Recycling**: a lantern starts fading out once it leaves the play strip (120 m × 400 m ahead of the
     camera along the current, plus 10 m behind) or its age passes its life. It respawns when its fade
     reaches 0, and fades in over 1 s (§5.4).
  Yaw stays at each lantern's random initial value. The vorticity-driven spin belongs to the flow field (M4).
- **Measurements** (`sim::LanternStats`, shown in the panel and printed by `--screenshot` runs):
  - overlapping pairs after the step and the deepest overlap, the worst overlap since the last respawn,
    and the contact pair-steps resolved;
  - mean drift speed along the current;
  - mean and max tilt, rms vertical speed, and mean |y − target|;
  - lantern counts by distance band (< 20 m, 20–80 m, > 80 m);
  - CPU time per step.
- **`render::LanternRenderer`** (`src/render/LanternRenderer.*`, `shaders/lantern.*`,
  `shaders/common/lantern.glsl`) builds one unit-size mesh and draws every lantern with instancing. Each
  instance carries a model matrix (translate · tilt · yaw · scale) plus tint, glow, fade, and a random value,
  in a VBO streamed (orphaned) every frame. `gfx::Mesh` gained `setInstanceAttribs` and `drawInstanced`.
  - Mesh: the float (1.3 × 0.06 box), 12 frame beams 0.03 wide around a body 1.15 × as tall as it is wide,
    and 4 paper side panels set 0.015 inside the frame's outer faces (top open). The proportions live in
    `src/sim/LanternShape.h`, shared by the sim and the renderer.
  - Draw calls: floats and frames in 1 opaque instanced draw, after the water. Paper panels in 1
    alpha-blended draw (alpha 0.85, depth test on, no depth write), after the city lights. Instances are
    sorted back to front each frame.
  - Paper: the per-lantern tint lies between cream (1.0, 0.85, 0.6) and orange (1.0, 0.6, 0.3). The
    emissive term is tint × candle color × glow × falloff from the candle at (0, 0.15 · size, 0). The
    falloff is squashed vertically, so the lower middle of each panel is brightest, as in the photo. A
    faint fibre pattern (footprint-filtered `fbm2`) modulates it, and 35 % of the panels get a column of
    dark glyph blocks (the optional §7.1 text band, faded out once a glyph is smaller than a few pixels).
    The outside also gets diffuse sky and sun light.
  - Wood (float and frame): hemisphere ambient (the sky in the facing direction, blending toward the water
    color for downward faces), a weak sun term, and the candle light on faces that see the candle.
  - The glow is constant (no flicker until M5). Fog matches the water's.
  - Debug view: "Show circles" draws each lantern's collision circle on the water, red while it overlaps.
- **Shared lighting**: `common/lighting.glsl` gained `sunVisibility`, `sunDiffuse`, and
  `hemisphereAmbient`. `sunSpecular` now uses `sunVisibility` (same result as before).
- **`WaveModel`** exposes `phasesAt(t)` and `height(xz, phases)`, so the 800 corner queries in a step share
  one phase computation. `sample()` uses the same search (`findRest`). The wave check still passes:
  CPU vs GPU 7e-7 m, mesh max 8.6 mm.
- **UI**:
  - Scene: lantern count (20–500), lantern seed, "Respawn all".
  - New **Flow** section: drift speed and direction.
  - New **Lantern physics** section (open by default): every physics value, a "Spawning and recycling"
    subsection, and the readout listed under Measurements.
  - New **Lantern look** section: paper, candle, and wood colors and strengths.
  - Performance: lanterns simulated and drawn, and the lantern step time.
  - Waves now starts collapsed.
- **CLI**: `--lanterns <N>` overrides the count. Screenshot runs print two `[Lanterns]` lines.

### Decisions
- **Buoyancy and tilt damp the velocity relative to the surface**: `velY += (k (target − y) +
  c (d target/dt − velY)) dt`, and the same for tilt. The plan's form damps the absolute velocity. With k = 40,
  that makes a float lag the 12 m swell by about 30°, a mean gap of 35 mm between float and water (measured).
  Water drag acts on the relative velocity, and with it the mean gap is 8–11 mm. That is about the
  CPU-vs-mesh error of the wave grid (M2: up to 8.6 mm). k and the damping ratio keep the plan's defaults.
- **Collision radius 0.92 × size instead of 0.6 · √2 = 0.85 × size.** 0.92 is the float's half-diagonal.
  With 0.85, two rotated floats could overlap by up to 0.14 × size at the corners while the circles still
  cleared each other. 0.92 also covers the top of the body at the measured max tilt.
- **Where lanterns spawn, and why the respawn rule is non-trivial.** The plan asks for "denser and smaller
  with distance" and recycling "near the camera side".
  - My first version respawned recycled lanterns with the same distribution as the initial ones. After
    200 s the foreground had emptied: the current moves a lantern through the first 15 m in about 100 s,
    shorter than its life.
  - The current fix comes from the steady state of the 1D drift-death balance v ρ' = S − ρ/τ:
    - **Target density.** ρ(d) ∝ d^−0.8 along the strip, starting 4 m ahead.
    - **Beyond d\* = v p τ ≈ 20 m.** Respawns are placed by rejection sampling with the source
      S ∝ ρ (1 − v p τ / d).
    - **Closer than d\*.** No placement can keep the falloff there, because lanterns drift out faster
      than they die. About 46 % of respawns instead go to an entry zone 1–4 m in front of the camera
      (mostly below the reference view) and drift into view. Their rate makes the inflow, thinned by
      deaths over the decay length v τ, meet the target at d\*.
    - **Initial placement** samples the same steady-state profile, so there is no transient.
  - **Lifespans are memoryless**: 10 s + an exponential with mean 155 s (mean 165 s). With uniform lives
    (my first try: 90–240 s), every lantern born near the camera died after drifting 13–36 m, which drained
    the 20–80 m band (64 → 45).
  - I verified the scheme with a small 1D Python model before porting it.
  - Lateral placement: inside a wedge (half-width 3 m + 0.8 · d, capped at the 60 m strip half-width) that
    follows the reference view's field of view. Sizes are uniform in 0.25–0.45 m, scaled down to 75 % at
    the far end.
- **Popping.** Spawning and recycling both fade over 1 s:
  - The emissive glow ramps with the fade (§5.4), and the paper's alpha does too.
  - The opaque float and frame dissolve with a 4×4 ordered dither, so they keep writing depth.
  - New lanterns start at rest on the surface (height and tilt already at their targets), so they don't
    bounce.
- **Candle color.** The paper's emissive term is multiplied by a warm candle color (1.0, 0.6, 0.25), the
  §7.5 light color. With only the plan's paper tints, the bright paper tone-mapped to neutral white in test
  renders. The photo's lanterns are cream-orange.
- **Play-strip anchor**: the camera's XZ, oriented along the current rather than the view, so turning the
  camera doesn't recycle anything. Moving the camera does recycle lanterns that fall outside the strip, with
  the fade.
- **Paper ordering inside one instanced draw.** Each instance's 4 inward-facing panels come before its 4
  outward-facing panels in the index buffer, with back-face culling. Primitives rasterize in order, so a
  lantern's far panels (seen from inside) blend before its near panels in a single draw call. Sorting the
  instances back to front orders the lanterns themselves.
- Material constants that aren't parameters (glow vertical squash, inner-face boost, fibre frequency, hash
  salts) are `#define`s in `common/lantern.glsl`. The candle height comes
  from `LanternShape.h` as a uniform.

### Deviations / known limits
- Yaw spin from vorticity (§5.4 step 4) is not in M3. It needs the curl-noise flow field from M4.
- The lanterns don't show up in the water yet. Their reflections and point lights come in M6, so in M3 the
  water near a lantern stays dark.
- Lanterns beyond about 250 m are a pixel or less at 1280×720 and can shimmer. The far-tier glow billboards
  in M8 replace them.
- `LanternSim::sync` drops lanterns off the end of the list when the count is lowered in the UI, so those
  vanish without a fade. Raising the count fades the new ones in. Changing the lantern seed takes effect on
  "Respawn all".
- Retina (2560×1440) frame times vary a lot between single runs on this machine. The first run after an idle
  period is 2–4× slower in both CPU and GPU time, which looks like clocks ramping up. The table below uses
  back-to-back warm runs.

### Measurements (Apple M4, macOS, Release, hidden window, vsync off, reference camera, warm runs)
| Run | Framebuffer | Avg frame time | FPS | GPU scene | GPU post | Lantern step |
|---|---|---|---|---|---|---|
| `--frames 600 --window 640x360 --no-ui` (200 lanterns) | 1280×720 | 3.12–3.21 ms | ~315 | 1.62 ms | 0.12 ms | 0.19 ms |
| same, `--lanterns 500` | 1280×720 | 3.91 ms | ~256 | 1.77 ms | 0.09 ms | 0.47 ms |
| `--frames 600 --no-ui` (200 lanterns) | 2560×1440 | 6.5–16 ms | 62–153 | 4.0–10.5 ms | 1.1–2.8 ms | 0.18 ms |
| same, `--lanterns 500` | 2560×1440 | 7.7–7.9 ms | ~128 | 4.5–5.3 ms | 1.15–1.27 ms | 0.47 ms |

At 2560×1440 the GPU time swings by more than 2× between identical runs, in both directions. For example,
200 lanterns has measured slower than 500 in back-to-back runs. The workload doesn't explain that, so it
looks like clock or power state. The best runs match the 720p results scaled by pixel count; every run is
above 60 FPS.

The lanterns add about 0.1 ms of GPU time at 1280×720 (scene 1.54 → 1.62 ms vs. M2) and 2 instanced draw
calls (16 draw calls per frame in total). Two fixed steps per frame cost about 0.4 ms of CPU for 200 lanterns, within the 3 ms simulation
budget (§13), which also has to cover the particles from M5.

Long runs (`--window 320x180`; the sim is deterministic, so these are exact):
| Sim time | Respawns | Contact pair-steps resolved | Overlapping pairs after any step | Lanterns < 20 m / 20–80 m / > 80 m |
|---|---|---|---|---|
| 5 s | 0 | 0 | 0 | 43 / 58 / 99 |
| 100 s | 108 | 2,444 | 0 | 38 / 60 / 102 |
| 200 s | 229 | 7,665 | 0 | 45 / 55 / 100 |
| 400 s | 477 | 10,193 | 0 | 45 / 52 / 103 |
| 600 s | 736 | 18,472 | 0 | 47 / 59 / 94 |

With 500 lanterns, 100 s of sim time had 279 respawns and resolved 6,347 contact pair-steps, with no
overlap left after any step. The bands held 66 / 143 / 291 lanterns.

### Acceptance check (M3)
- Clean Release build (`--clean-first`): **0 warnings, 0 errors**. The Debug build ran with `GL_CHECK` active
  and collision circles on, and reported no GL errors. ✔
- Procedural instanced lantern mesh with paper material and a constant glow: see `docs/screenshots/m3.png`
  (reference shot after 10 s). The lanterns are warm cream-orange with brighter lower halves, dark thin
  frames, dark floats, and glyph bands on some panels. ✔
- **200 lanterns bob and tilt believably with the waves**:
  - rms vertical speed 0.24–0.30 m/s, the scale of the swell's own vertical motion;
  - mean tilt 2.6–3.1°, max 11–17°, within the 20° limit;
  - mean gap to the surface 8–11 mm.
  A temporary close-up camera showed the floats sitting in the water at the waterline. ✔
- **Drift slowly toward the horizon**: the mean velocity along the current is 0.149–0.151 m/s (target
  0.15). ✔
- **Never overlap**: 0 overlapping pairs (tolerance 1 mm) after every step of every run, including 600 s
  (18k contacts resolved) and 500 lanterns. The panel shows the live count, and "Show circles" shows them
  on the water. ✔
- **Recycle without popping**: every spawn and recycle fades over 1 s (glow ramp, paper alpha, dithered
  wood). A frame taken mid-fade showed dimmed, dissolving lanterns and no hard edge. The density by
  distance band stays within about ±15 % of its starting value over 600 s, so the foreground doesn't
  empty. ✔
- `--screenshot ... --frames N` exits with code 0; `--camera reference` selects the reference shot. ✔

## M4 — Flow field (2026-11-12)

### What was done
- **3D simplex noise with derivatives** (`src/sim/Noise.*` ↔ `simplex3` in `shaders/common/noise.glsl`; each
  names its twin). `simplex3(p, seed)` returns the value, the analytic gradient, and the analytic XY
  Laplacian ∂²/∂x² + ∂²/∂y² (CPU only, for the vorticity). Lattice corners are hashed with the same 32-bit
  integer hash on both sides (`hashU32`, lowbias32), so CPU and GLSL pick identical gradients; the 12
  cube-edge gradients and all constants are shared `#define`s / `constexpr`s.
- **`sim::FlowField`** (`src/sim/FlowField.*` ↔ `shaders/common/flow.glsl`) implements §5.2:
  u = U_drift + s′·curl ψ(x·f, t·τ) + u_stokes with curl = (∂ψ/∂z, −∂ψ/∂x). The XZ position maps to the
  noise's XY and time to its Z. Defaults: drift 0.15 m/s, f = 0.05 /m, s = 0.25 m/s, τ = 0.05, seed 1.
  - Stokes drift: Σ ωᵢ kᵢ Aᵢ² Dᵢ over the current wave set, times a UI multiplier (default 1). It is
    recomputed whenever the waves change. Default: (0.0228, −0.0946) = 0.097 m/s at 14° (the waves'
    mean direction), giving a uniform current of 0.2456 m/s.
  - Vorticity ω_y = s′·f·∇²ψ, evaluated analytically (same sample as the velocity).
  - `configure()` is called whenever the waves are regenerated, so the CPU current and the GPU uniforms
    always use the same values.
- **Lantern drift and spin** (`LanternSim`):
  - Drift step: `velXZ += (u(x, t) + wander − velXZ)·drag·dt`, with u sampled at each lantern.
  - Yaw (§5.4 step 4): a new `yawRate` relaxes toward `yawSpin · ω` at rate `yawDamping` (defaults 0.5 and
    0.5 /s), and `yaw` integrates it. New lanterns spawn with the local flow velocity and spin, so nothing
    jerks after a fade-in.
- **Clumping metric**: every 12 steps (0.1 s) `LanternSim` computes the mean nearest-neighbour distance
  (brute force O(n²), included in the measured step time), for all lanterns and for those < 80 m ahead.
  The first value after a count change or "Respawn all" is the baseline. Stats keep the current ratio, its
  running min and max, and a 1 s history (3 min window).
- **Debug views** (`render/FlowDebug.*`, `render/LanternTrails.*`):
  - **Flow arrows** (`flow_arrows.vert` + `debug_lines.frag`): an attribute-less instanced grid of arrows
    (default 2.5 m spacing over ±50 m → 1681 arrows) centered ahead of the camera and snapped to the
    spacing. The **vertex shader evaluates the current with the GLSL noise**, so the arrows show the GPU
    twin. Each arrow points along u, is as long as the distance travelled in 4 s, and is colored by
    speed. The shaft is split into 6 segments that each follow the Gerstner surface, so wave crests don't
    cut it. The arrows fade with distance.
  - **CPU vs GPU flow check** (`flow_check.frag`, panel button, CLI `--flow-check`): 256 random points
    within ±300 m are evaluated in a fragment shader into an RG32F target, read back, and compared with
    `FlowField::velocity`. The tolerance is 1e-4 m/s; `--flow-check` exits with code 4 on failure.
  - **Lantern trails**: each lantern's position every 0.5 s of sim time over the last 40 s, drawn as
    fading lines; the trail resets when the lantern respawns. Useful from the new high camera.
- **High camera** (`--camera high`, panel "High view"): orbit camera 75 m from a point 35 m ahead, pitch
  −65°, to look at the eddies from above.
- **UI**: the Flow section is open by default. It has all the flow parameters (drift, direction, swirl
  strength, frequency, time scale, seed, Stokes multiplier); readouts for the Stokes vector, uniform
  current, lantern swirl speed, and yaw rates; the arrows and trails toggles with their settings; the
  **spacing readout** (current mean NN distance vs. start, ratio min/max, green within ±20 % and red
  outside, and a plot of the ratio over time); and the flow check. Lantern physics gained yaw spin and
  yaw damping and now starts collapsed. Performance shows the arrow count.
- **CLI**: `--camera high`, `--flow-check`, `--flow-arrows`, `--trails`, `--seed <N>` (lantern seed).
  Screenshot runs print new `[Flow]` and `[Spacing]` lines (and `[FlowCheck]` with `--flow-check`).

### Decisions
- **Curl strength is an rms speed.** Raw simplex noise (value scale 76, kernel radius² 0.5) has
  rms |∇ψ| ≈ 2.45 per unit noise coordinate, measured over 10⁶ samples. `FlowField` divides by that
  (`kCurlRms`), so s = 0.25 m/s really is the rms swirl speed. Without it, the plan's s would give ~0.6 m/s
  of swirl, 4× the drift, and lanterns would loop backwards. The measured lantern |v − uniform| rms is
  0.234–0.25 m/s.
- **Kernel radius² 0.5** (not 0.6): with 0.6 the kernels reach past the simplex and the gradient jumps at
  cell faces. The harness confirmed continuity and that analytic and finite-difference gradients and
  Laplacians agree.
- **Integer hash instead of the usual mod-289 permutation polynomial**: the float permutation loses
  precision in GLSL far from the origin, and the integer hash gives bit-identical lattice choices on CPU and
  GPU. The flow check measures a max error of 1.2e-6 m/s (float rounding).
- **Stokes multiplier default 1** (as the plan says). It raises the overall drift from 0.15 to 0.25 m/s and
  turns it 14° toward the waves' direction. The lanterns still read as slow; if this is too fast, lower the
  multiplier or the drift.
- **Respawn scheme adapted to the faster, swirling current** (the M3 scheme assumed 0.15 m/s straight ahead):
  - The respawn plan uses the uniform current's component along the strip (0.25 m/s) instead of the drift
    setting, so d\* and the entry rate match the real inflow.
  - The initial placement now includes the entry zone (it was missing in M3, so the near band started
    too full and then thinned).
  - The lateral width in the inflow region (closer than d\*) is constant, the wedge width at the midpoint
    between the near limit and d\*. In M3 the wedge widened from the camera, so a narrow entry stream
    spread over a wide area and the near NN distance grew.
  - A lantern that leaves the strip **sideways** (which swirl now causes) respawns at the same distance
    instead of being re-placed by the global profile. Otherwise side exits from the far water slowly moved
    lanterns toward the camera.
- **Clumping check uses all lanterns**, because the acceptance criterion is about the eddies clumping
  lanterns together. The < 80 m value is shown as a second readout: it also reacts to the respawn scheme's
  near-camera density, which has nothing to do with the swirl (see the control runs below).
- **Arrows on the GPU**: the arrows are where the GLSL twin is visible, as the plan asks. The CPU twin
  drives the lanterns, and the flow check compares the two numerically.
- **Yaw as relaxation, not direct integration of ω**: `yawRate` follows `yawSpin · ω` with time constant
  1/yawDamping = 2 s ("plus damping" in §11). This keeps spawns and eddy edges smooth. Measured yaw rates:
  mean ~2 °/s, max ~7 °/s.
- Shader constants (arrow segments, head size, lift, colors, simplex constants) are `#define`s in the
  shaders or `common/`. Everything the user might tune is in `Params::Flow` / `Params::LanternPhysics`.

### Deviations / known limits
- **Eddies are gentle, not closed loops.** With τ = 0.05 the noise pattern changes over ~10–20 s, and the
  uniform current (0.25 m/s) is about as fast as the swirl, so lanterns weave and slowly turn rather than
  circling. This fits "swirl in gentle eddies while drifting overall"; turning the drift and Stokes down in
  the panel gives visible loops.
- **The near-band (< 80 m) spacing drifts down over minutes** (ratio min 0.74–0.93 at 2 min, 0.70–0.87 at
  10 min, seeds 1–3). Control runs show it is not caused by the swirl: with the curl off it drops to
  0.68–0.74 too, and with the M3 flow to 0.83–0.84. The cause is the faster drift with the M3
  "entry zone + wedge" respawn scheme. The all-lantern metric, which the acceptance check uses, stays
  within ±20 %. The lantern-count bands only move slightly (seed 1: 44/52/104 → 36/59/105 after 600 s).
- The flow arrows draw over the lantern paper, because the paper doesn't write depth.
- F5 reload of the new shaders was not exercised interactively. They go through the same
  `Shader::reload()` path as the others.
- The GPU timer keeps switching between a fast and a slow clock state between runs (post-processing, which
  is the same work in every run, measures 0.07–0.13 ms or 1.1–1.2 ms). Every run with arrows or trails on
  landed in the slow state, including trails alone, which only add a few thousand line vertices. Their
  real GPU cost could therefore not be isolated, so the table gives CPU frame times for those runs.

### Measurements (Apple M4, macOS, Release, hidden window, vsync off, reference camera, 1280×720 framebuffer)
| Run (`--frames 1200 --window 640x360 --no-ui`) | Avg frame time | FPS | GPU scene | GPU post | Lantern step |
|---|---|---|---|---|---|
| default (200 lanterns), warm | 3.11–3.12 ms | ~320 | 1.61 ms | 0.10 ms | 0.22 ms |
| `--lanterns 500`, warm | 3.95–3.97 ms | ~253 | 1.75 ms | 0.07–0.13 ms | 0.65–0.72 ms |
| `--flow-arrows --trails` (slow state) | 4.85–12.1 ms | 83–206 | 6.8–7.1 ms | 1.12–1.16 ms | 0.44–1.1 ms |
| `--lanterns 500 --flow-arrows --trails` (slow state) | 7.1–7.6 ms | 132–141 | 7.8–7.9 ms | 1.13–1.17 ms | 1.46–1.60 ms |

Compared with M3 (3.12–3.21 ms, step 0.19 ms), the curl-noise current and the spacing metric together cost
about 0.03 ms per step for 200 lanterns. Default frame cost is
unchanged (16 draw calls). Arrows and trails add one draw call each.

Flow check (`--flow-check`): PASS on every run, CPU vs GPU max 1.2e-6 m/s (Release) and 7.1e-7 m/s (Debug),
max sampled speed ~0.76 m/s. The wave check still passes (CPU vs GPU ~7–8e-7 m, mesh max 8.0–9.6 mm).

Spacing over time (mean nearest-neighbour distance ratio to its start, min–max over the run, 200 lanterns,
reference camera; the sim is deterministic):
| Seed | All, 2 min | All, 10 min | < 80 m, 2 min | < 80 m, 10 min (min) |
|---|---|---|---|---|
| 1 | 0.884–1.000 | 0.848–1.000 | 0.775–1.059 | 0.747 |
| 2 | 0.905–1.036 | 0.859–1.036 | 0.737–1.015 | 0.704 |
| 3 | 0.937–1.147 | 0.856–1.147 | 0.933–1.139 | 0.872 |

Control runs at 2 min: curl off: all 0.883–1.019 (seed 1) and 0.923–1.033 (seed 2), near min 0.735 and
0.680. M3 flow (no curl, no Stokes): all 0.937–1.031 and 0.969–1.104, near min 0.832 and 0.843. Adding the
swirl doesn't make the spacing worse than the plain current.

Collisions: 0 overlapping pairs after every step in every run (e.g. 10,352 contact pair-steps in 120 s).

### Acceptance check (M4)
- Clean Release build (`--clean-first`): **0 warnings, 0 errors**. The Debug build reported no warnings in
  our code and no GL errors with `GL_CHECK` active, and both checks passed there. ✔
- Curl-noise current + Stokes drift: `FlowField` (CPU) and `flow.glsl` (GPU) use the same noise; the flow
  check agrees to 1.2e-6 m/s. ✔
- Flow-arrow debug view: `--flow-arrows` or Flow → Show arrows. See `docs/screenshots/m4.png` (reference
  shot at 120 s with arrows and the panel showing the spacing readout) and `docs/screenshots/m4_high.png`
  (high view at 120 s with arrows and 40 s trails). The trails weave with the arrows' eddies while the
  whole field moves toward the horizon. ✔
- Yaw spin from vorticity (yawSpin 0.5 with damping): mean ~2 °/s, max ~7 °/s. ✔
- **No clumping**: the panel shows the mean nearest-neighbour distance. Over 2 minutes it stays within
  0.88–1.15 of its start for seeds 1–3 (±20 % allowed), and within 0.85–1.15 even over 10 minutes. ✔
- `--screenshot ... --frames N` exits with code 0; `--camera reference` selects the reference shot. ✔

## M5 — Fire particles (2026-11-13)

### What was done
- **`fx::ParticleSystem`** (`src/fx/ParticleSystem.*`): a generic CPU particle pool. It has a fixed
  capacity, a free-list stack plus a dense alive list, and swap-remove on death, so nothing is allocated
  per frame. Each particle stores position, velocity, age, life, start and peak size, a seed, a type, and
  its owner (index and seed). `emit()` returns `nullptr` when the pool is full and counts the particle as
  dropped. `update(dt, forces, keep)` is a template: the caller supplies the force callback (acceleration
  and age rate) and the keep callback (containment). It integrates with semi-implicit Euler, then ages,
  then culls. Counters: alive, emitted, dropped, culled.
- **`fx::FireEmitter`** (`src/fx/FireEmitter.*`, §6.2) runs inside the fixed step, after the lantern step.
  Particles live in each lantern's local space, measured in lantern sizes, so the flame follows the lantern
  as it bobs, tilts, drifts, and spins, and scales with it.
  - Emission at a wick disc (radius 0.012) above the candle, at `spawnRate · flicker · fade` per second
    (default 60/s, life 0.35–0.6 s, initial upward speed 0.25–0.4 sizes/s).
  - Forces:
    - buoyancy along *world* up transformed into lantern space, so the flame stays upright when the lantern
      tilts;
    - curl turbulence from the M4 `simplex3` (normalized by `FlowField::kCurlRms`), ramping from 0.3 to 1
      over each particle's life;
    - a spring toward the axis plus sideways drag, which gives the teardrop shape;
    - particles above 80 % of the inner height age 4× faster.
  - Size grows to 1.6× its start value at half its life, then shrinks to 0.
  - **Containment**: a particle is removed as soon as its sprite's bounding radius (half the diameter ×
    max(stretch, 1)) leaves the inner box between the frame's inner faces (half-width 0.47, height
    0.06–1.21). New particles are emitted before the update, so they are checked before they are ever
    drawn. Particles whose lantern respawned are removed (owner seed mismatch).
  - Owns the nearest-lantern flicker history (2 s) shown in the panel and records the maximum sprite
    reach for the containment check.
- **`sim::Flicker`** (`src/sim/Flicker.*`, §5.5): f(t) = 0.9 + amplitude · (0.12 · fbm(3.1 · speed · t + o₁)
  + 0.06 · fbm(11.7 · speed · t + o₂)) + gust, clamped to [0.6, 1.2].
  - Gusts are Poisson events, with each lantern's mean interval in 8–20 s (picked by its seed). A gust is a
    0.3 s sine-shaped dip of depth 0.3.
  - The paper glow follows f through a 50 ms smoother.
  - f drives the spawn rate. The smoothed glow drives the paper's emissive term and the wood's candle
    light, through the lantern instance data.
  - Updated in `LanternSim::step` before the physics, and reset when a lantern respawns.
- **Rendering** (`src/render/ParticleRenderer.*`, `shaders/particle.*`, `shaders/common/particles.glsl`):
  - One instanced draw of camera-facing quads. Each instance carries the world position and diameter,
    plus its life fraction, the lantern's fade, and the max diameter. The instance buffer is streamed with
    orphaning (`GL_STREAM_DRAW`).
  - Blending is additive (`GL_ONE, GL_ONE`), with the depth test on and depth write off.
  - Sprite falloff is (1 − r²)², and quads are stretched 1.35× along the camera's up vector.
  - The color over life comes from 4 HDR stops on the GPU (white-yellow → orange → red → dark red), and
    alpha fades in at birth and out after the second stop.
  - **Soft particles**: the scene depth is blitted into a depth-only FBO (`Framebuffer` gained a depth-only
    mode) right before the fire pass. The fragment shader fades each sprite out within 2 cm (linear depth)
    of the geometry behind it.
  - **Small sprites**: a sprite smaller than `minPixels` (1.5 px at 720p, scaled with the framebuffer
    height) is enlarged and dimmed by the same area ratio, so distant flames keep their brightness
    without aliasing. The enlargement is capped at 0.5 × the lantern size.
  - Fog attenuates the fire the same way as the paper.
- **Paper drawn around the fire**: the paper draw is split in two.
  - The far (inward-facing) panels draw before the fire. They use alpha blending, write depth, and fade
    with a 4×4 ordered dither instead of alpha.
  - The near (outward-facing) panels draw after the fire, with no depth write and an alpha fade, so the
    flame glows through them.
  - `gfx::Mesh` gained `drawInstancedRange`; the M3 index order (inward half first) made the split free.
  - Pass order: solid → city lights → paper far → fire → paper near → debug lines.
- **Follow camera** (`--camera lantern`, panel "Follow lantern"): an orbit camera 1.4 m from the
  faded-in lantern nearest a point 6 m ahead (yaw 25°, pitch −10°). The camera follows the lantern's
  body every frame and picks a new one when it recycles. Used to check the flame up close and that it
  follows the lantern.
- **UI**:
  - New **Fire** section: on/off, burning-lantern limit, capacity, flame size, spawn rate, life,
    turbulence, and buoyancy. It also has *Motion* (speeds, shape forces, sprite size and growth) and
    *Color over life* (colors, stops, sprite look) subsections and a readout: alive /
    capacity, burning, emitted, dropped, culled, sim and upload ms, and the max sprite reach (green while
    inside).
  - New **Flicker** section: every parameter, a readout (mean, min, max, gusts), and a plot of the nearest
    lantern's f(t) over the last 2 s.
  - Fire and Flicker are open by default; Flow now starts collapsed.
  - Camera gained "Follow lantern". Performance shows particles and the fire's sim and upload times.
- **CLI**: `--camera lantern` and `--no-fire`. Screenshot runs print two `[Fire]` lines and a `[Flicker]`
  line.

### Decisions
- **Units.** The plan's fire speeds (0.25–0.4, buoyancy 1.5, …) only make sense in lantern sizes:
  0.3 m/s would carry a particle out of a 0.3 m lantern in under a second. All fire parameters are in
  sizes, sizes/s, and sizes/s², so the same values work for every lantern size.
- **Splitting the paper around the fire was required.** The first version drew the fire after the whole
  paper draw. The far inner panel was then blended over the flame too, so the flame sat behind two layers
  of 0.85-alpha paper and only about 2 % of it showed. The far panels write depth so the soft-particle
  fade sees them. They use a dithered fade because a depth-writing blended surface can't fade with alpha.
- **Depth copy instead of sampling the bound depth attachment**: GL 4.1 has no texture barrier, and
  sampling an attachment that is bound for depth testing is a feedback loop. A `glBlitFramebuffer` of
  depth into a separate FBO costs one blit per frame.
- **Sprite size 0.08, intensity 1.2** (the plan leaves them open). At 0.055 the flame read as a thin line,
  and at 0.22 intensity it barely showed through the paper. The paper glow is now 5.5 (was 5.0), because
  the flicker averages about 0.9.
- **No sprite rotation and no texture**: the falloff is analytic and the sprites are radially symmetric, so
  rotating them would change nothing.
- **Burning-lantern limit defaults to 500** (every lantern burns). Distance-based LOD is M8. The emitter
  already picks the nearest N with `nth_element`, and the per-lantern rate ramps over 0.5 s, so changing
  the limit doesn't pop.
- **Owner seed on each particle**: a respawned lantern reuses its slot index. Without the seed check, the
  old flame would jump to the new position.
- Constants that aren't parameters are `#define`s in `common/particles.glsl` (birth fade) or named
  `constexpr`s: the 720p reference height for `minPixels` and the max sprite diameter in
  `ParticleRenderer`, and the turbulence ramp and peak-size age in `FireEmitter`.

### Deviations / known limits
- **Particle count at the defaults is right at 5,000**: 200 lanterns × 60/s × ~0.43 s mean life gives a mean
  of 5,021 (min 4,933, max 5,121, over 18–120 s runs). It is not reliably above 5,000. With
  `--lanterns 500` it is 12,375–12,713 at 188 FPS. The 60 FPS part of the criterion holds well above the
  5,000 mark either way. The spawn rate and lantern count are both in the panel.
- The flow arrows (M4) are now hidden by the lanterns' far paper panels, which write depth. That is more
  correct than before, when the arrows drew over the paper.
- **Sprites are culled, not clipped**: a particle that drifts toward a wall disappears at once, as soon as
  its sprite bound touches the wall. Its sprite is small and fading by then, and in the runs below the
  maximum reach was only 25 % of the half-width, so culls are rare (76 in 18 s).
- **2560×1440 timing is unreliable on this machine** (as in M3 and M4). Fire-on runs measured 7.3–19.5 ms.
  To find out whether the fire caused this, I ran temporary tests:
  - the depth copy without the fire draw: slow;
  - the fire draw without the depth copy: slow;
  - neither, with only the CPU simulation running: also slow (17.8–19.3 ms);
  - the full pass: fast in one run (7.6 ms).
  `--no-fire` also had a 16 ms run. Post-processing, which does the same work in every run, doubles
  (1.1 → 2.5 ms) in the slow runs. This points to the GPU clock state, not to the fire's own cost. The
  tests were removed afterwards.

### Measurements (Apple M4, macOS, Release, hidden window, vsync off, reference camera)
1280×720 framebuffer (`--window 640x360 --no-ui`):

| Run | Clock state | Avg frame time | FPS | GPU scene | GPU post | Fire sim / frame | Sprite upload | Particles alive |
|---|---|---|---|---|---|---|---|---|
| default (200 lanterns) | fast | 3.65 ms | ~274 | — | — | 0.42 ms | 0.05 ms | ~5,000 |
| `--no-fire` | fast | 3.14 ms | ~318 | — | — | — | — | 0 |
| `--lanterns 500` | fast | 5.32 ms | ~188 | 1.86 ms | 0.14 ms | 1.05 ms | 0.12 ms | 12,375–12,713 |
| `--lanterns 500 --no-fire` | fast | 3.96 ms | ~253 | — | — | — | — | 0 |
| default, `--frames 1200` | slow | 11.4–12.5 ms | 80–88 | 7.3 ms | 1.24 ms | 1.23–1.26 ms | 0.15 ms | 4,933–5,121 |
| `--no-fire`, `--frames 1200` | slow | 11.1 ms | ~90 | 7.0 ms | 1.13 ms | — | — | 0 |

In the fast state, the fire adds about 0.5 ms per frame at 200 lanterns (0.42 ms CPU simulation, 0.05 ms
upload, and a small GPU cost), and about 1.4 ms at 500 lanterns. That fits the 3 ms simulation budget
(§13), together with the 0.2–0.7 ms lantern step. Draw calls: 18, two more than M4's 16: the paper is now
two ranged draws of the same mesh, and the fire is one instanced draw. The depth blit isn't a draw call.

2560×1440: `--no-fire` 6.4 ms in the fast state; fire on 7.3–7.7 ms in the fast state and 17–19.5 ms in
the slow state (see the limits above). Every run is above 50 FPS, and the target resolution is above
80 FPS even in the slow state.

Over 2 minutes (7,200 frames, 200 lanterns): alive min 4,874, mean 5,005, max 5,127, and 0 dropped.
About 800 particles were culled by containment. The max sprite reach was 0.27 of the inner half-width
and 0.54 of the paper top. Flicker: mean ≈ 0.89, range 0.60–1.05, 1,874 gusts. The wave check (6.4 mm)
and flow check (9.2e-7 m/s) still pass.

### Acceptance check (M5)
- Clean Release and Debug builds: **0 warnings, 0 errors**. The Debug run, with `GL_CHECK` active,
  reported no GL errors. ✔
- Generic `ParticleSystem` (pool, instanced draw, soft sprites, soft-particle depth fade), `FireEmitter`
  in lantern-local space with color over life, turbulence, and containment, and `Flicker` driving the
  spawn rate and the paper glow, with the paper drawn after the fire. ✔
- **Small teardrop flame in each nearby lantern that glows through the paper**: see
  `docs/screenshots/m5.png` (reference shot at 10 s with the panel) and `docs/screenshots/m5_close.png`
  (follow camera). The close-up shows a bright yellow-white core narrowing into an orange tip, behind
  the paper. ✔
- **Flickers**: f stays within 0.60–1.05 with gusts every 8–20 s per lantern. The panel plots the nearest
  lantern's f; both the spawn rate and the paper glow follow it. ✔
- **Follows the lantern**: particles are simulated in lantern space and transformed by the lantern's model
  matrix at draw time. A respawned lantern's particles are removed. The follow camera keeps the flame
  centered in its lantern while the lantern bobs and drifts. ✔
- **Never outside the paper walls**: every particle's sprite bound is tested against the inner box after
  every step, including the step it is born in. Measured max reach: 0.25–0.27 of the half-width and 0.54
  of the top, so no sprite comes close to a wall or the open top. ✔
- **≥ 5,000 live particles at 60+ FPS**: the defaults hold ~5,000 (mean 5,005–5,021, min 4,874). 500
  lanterns hold 12.4–12.7k at 188 FPS (720p). Both are above 60 FPS, including the slow clock state. ✔
  (see the count note under the limits)
- `--screenshot ... --frames N` exits with code 0; `--camera reference` selects the reference shot. ✔

## M6 — Reflections and lantern lighting (2026-11-13)

### What was done
- **Planar reflection** (`render/PlanarReflection.*`, §7.3), run before the main pass (§8 step 4).
  - Target: RGBA16F color + depth at half the framebuffer size (`Params::Reflection::resolutionScale`,
    1280×720 for a 2560×1440 framebuffer).
  - The mirrored context is the camera's view times diag(1, −1, 1), with the camera position mirrored too,
    so fog distances are the full path length via the water. `glFrontFace(GL_CW)` is set while it is
    active, because the mirror flips the winding.
  - Clip plane: `gl_ClipDistance[0] = dot(uClipPlane, world)` in `lantern.vert`, `shoreline.vert`, and
    `city_lights.vert`. `GL_CLIP_DISTANCE0` is enabled only in this pass, which keeps geometry above
    y = −0.3 m (`clipOffset`). That removes the ridge's submerged base but keeps whole floats even
    in a wave trough. `RenderContext` carries the plane (default "keep everything").
  - Content: shoreline ridge, lantern floats and frames, city lights, and the far and near paper panels.
    No sky and no fire (see Decisions).
  - The target is cleared to transparent black. Paper blends with
    `glBlendFuncSeparate(SRC_ALPHA, ONE_MINUS_SRC_ALPHA, ONE, ONE_MINUS_SRC_ALPHA)` and city lights with
    `(ONE, ONE, ZERO, ONE)`. The alpha channel is therefore the *coverage* by reflected objects, and the
    color is premultiplied by it.
  - Blur: one separable 9-tap Gaussian in 5 bilinear fetches (`gaussian9` in `common/bloom.glsl`,
    `blur.frag` mode 2) on all four channels. The default radius is 1 texel horizontally and 4 vertically,
    which already smears the reflection along the streak direction.
- **Water** (`water.frag`):
  - The planar texture is sampled at `gl_FragCoord / viewport + tilt · distortion`, where `tilt` is the
    per-pixel wave normal's horizontal part projected on the camera's right and forward axes (on the water
    plane).
  - Default distortion: 0.04 across and **0.25 along the view (6.25×)**. A facet tilted toward or away
    from the camera moves its reflection up or down the screen, so each lantern becomes a column of broken
    horizontal bands, as in the photo.
  - Composite: `color = mix(deep, sky · (1 − a), F) + planar.rgb · strength · max(F, minFresnel)`, plus
    the sun and lantern-light specular. The analytic sky reflection from M2 stays wherever the planar
    texture is uncovered.
  - With the reflection off, a 1×1 transparent texture is bound. Without it the Metal driver warns about
    an "unloadable" texture on the sampler.
- **`render::LightManager`** (§7.5) and **`shaders/common/lights.glsl`**:
  - Every frame it picks the 16 lit lanterns (fade > 0) nearest to the camera with `nth_element`.
    Lanterns more than one light radius behind the camera are skipped, because they can't light
    anything in view.
  - The result goes into a std140 **`LightBlock` UBO** (binding 2: `info`, `posRadius[16]`,
    `colorIntensity[16]`; the C++ mirror has a `static_assert` on its size).
  - Intensity = `intensity × lanternGlow(l) × fade × selection weight`. `lanternGlow()`, now shared by
    `LanternRenderer` and `LightManager`, is the 50 ms-smoothed flicker times the lantern's fixed glow
    variation: the exact value the paper's emissive term uses.
  - **Selection weight**: `smoothstep((d_cut − d) / band)`, where `d_cut` is the distance of the first
    lantern *not* chosen and `band` = 2 m. `d_cut` changes continuously over time, and a lantern's weight
    reaches 0 exactly when it swaps with the first one left out. So lights entering or leaving the set
    fade instead of popping, and no per-light state is needed.
  - Falloff: `(1 − (d/r)⁴)² / (d² + core²)`, with r = 4 m and core = 0.15 m. The window reaches exactly
    0 at the range.
  - Water: normalized Blinn-Phong (exponent 250, (n + 8)/8π) × Schlick Fresnel × n·l. At the low view
    this adds a short glitter column right under each nearby lantern.
  - Lanterns (`lantern.frag`): Lambert diffuse from the neighbours' lights on the floats, frames, and
    the paper. A lantern's own light is skipped: the vertex shader computes its world position as
    `vOwnLight`, and its own candle is already lit by the M3 candle term.
- **Pass order**:
  1. Upload the sky, waves, and lights blocks, then the lantern instances.
  2. Reflection pass, then blur.
  3. Main pass as in M5 (the water now samples the reflection).
  4. Post-processing.

  Draw calls: 25 (18 in M5 plus 5 reflection draws and 2 blur draws).
- **UI**:
  - New **Reflection** section: enabled, resolution, clip offset, distortion across/vertical, blur
    across/vertical, strength, min Fresnel, the target size and GPU time, and *Show texture*, which
    previews the blurred target in the panel.
  - New **Lantern lights** section: active count 0–16, radius, selection band, intensity, color,
    height, core radius, water specular and shininess, light on lanterns. Readout: active / candidates,
    distance range, the first lantern left out, weight sum, mean intensity, and the glow range.
  - Both new sections start open. Fire now starts collapsed so they fit; Flicker stays open.
  - Performance shows the reflection GPU time and the active light count.
- **CLI**: `--no-reflection` and `--lights <N>`. Screenshot runs print the reflection time in the `[GPU]`
  line and new `[Reflection]` and `[Lights]` lines.

### Decisions
- **The sky is not rendered into the planar reflection** (the plan lists it). The M2 water already
  reflects the analytic sky with the exact per-pixel wave normal, including the footprint-filtered
  clouds and the sun glitter. A half-resolution, blurred, screen-space-offset copy would look worse near
  the horizon and cost an extra sky pass. The planar target carries only the objects, and its coverage
  alpha cuts the sky out behind them, so a lantern's reflection hides the sky reflection it covers, as
  a real reflection does.
- **Fire particles are not in the reflection**, as the plan allows: the paper glow carries it. The point
  lights' specular adds the bright spot of the candle under each near lantern.
- **Object strength 2.5 and a Fresnel floor of 0.15** (plan: plain Fresnel).
  - The photo's camera is lower than the reference shot's 3 m. At our view angle, Schlick Fresnel is only
    0.05 on the near water (looking 30° down) but 0.3–0.5 at 20 m and beyond.
  - With plain Fresnel, the near reflections were barely visible and the mid-distance ones disappeared
    among the equally bright orange horizon glints. The paper (HDR ~2.7) is not much brighter than the
    horizon sky (1.9).
  - Raising only the strength would make the far streaks brighter than their lanterns. The floor lifts
    the near water alone. Both values are in the panel; strength 1 and floor 0 give the physical result.
- **Distortion tuning**: vertical 0.09 gave a blurred mirror image; 0.6 broke the near reflections into
  scattered blobs; 0.25 gives the photo's stacked bands. The mid-distance streak contrast barely
  changed between 0.25 and 0.6. It is limited by the bright sky glints, not by the streak length.
- **Light position: the paper body's middle (0.6 × size above the float bottom)**, not the wick (0.15 ×
  size), set by `Params::Lights::height`. The wick sits inside the box and only ~0.1 m above the water;
  what lights the surroundings is the glowing paper. At the wick height the specular highlight
  collapsed into one spot at the float's edge.
- **Selection by distance to the camera**, not to the view center: the lights matter most on the near
  water, where the specular glitter is resolved. Far lanterns keep their reflection streaks through the
  planar pass.
- The lantern instances are sorted back to front once, for the main camera, and the mirrored pass reuses
  that order. Seen from the mirrored camera, the two orders differ only when two lanterns are nearly
  the same distance away, and the paper's per-lantern blending hides that.
- Constants that aren't parameters are `#define`s in `common/lights.glsl` (max lights, own-light distance,
  1/8π) or named `constexpr`s (`kBlurGaussian`, `kMinScale`, `kMinBand`).

### Deviations / known limits
- §7.3's "sky in the reflection pass" is replaced by the analytic sky (above). §7.2's two scrolling noise
  detail normals are still not added (as in M2). The streaks come from the Gerstner normals alone.
- **Planar mirror at y = 0**: a lantern on a crest (up to +0.12 m) sees its reflection start slightly
  lower than the water right under it, and one in a trough slightly higher. The distortion and blur
  hide this at the reference view. Up close it can show as a small gap under a float on a crest.
- **Screen-space offset limits**: the offset is clamped to the screen, so a lantern right at the bottom
  edge can smear its streak against the edge. Reflections of things off-screen above the top edge
  (nothing in the reference view) are missing.
- The streaks are weaker inside the sun's glitter path (left of center), where the water already
  reflects the brightest sky. The photo also has a bright band there.
- **Flicker coupling is shared by construction, not measured.** The reflection pass draws the same
  instance buffer, with the same per-lantern glow, in the same frame as the paper. The point light uses
  the same `lanternGlow()` value. The `[Lights]` line reports the glow range of the lit lanterns
  (e.g. 0.73–1.02 at 10 s, 0.74–1.10 at 120 s), so the light intensities do follow the flicker.
- The neighbour light on paper also reaches the inner faces of the far panels through the near panel,
  as if the paper transmitted it. The effect is small.
- F5 reload of the changed shaders was not exercised interactively. They use the same
  `Shader::reload()` path, which re-applies all three UBO bindings.

### Measurements (Apple M4, macOS, Release, hidden window, vsync off, reference camera)
1280×720 framebuffer (`--frames 1200 --window 640x360 --no-ui`), fast clock state, two runs each:

| Run | Avg frame time | FPS | GPU reflection | GPU scene | GPU post | Draw calls |
|---|---|---|---|---|---|---|
| default (reflection + 16 lights) | 4.29–4.35 ms | ~230 | 0.32 ms | 2.17 ms | 0.22–0.24 ms | 25 |
| `--no-reflection` | 4.06–4.08 ms | ~245 | — | 2.06 ms | 0.24 ms | 18 |
| `--lights 0` | 3.89–3.91 ms | ~256 | 0.30 ms | 1.75 ms | 0.28 ms | 25 |
| `--no-reflection --lights 0` (= M5) | 3.68 ms | ~272 | — | 1.65 ms | 0.28 ms | 18 |
| `--lanterns 500` | 6.21 ms | ~161 | 0.17 ms | 2.49 ms | 0.15 ms | 25 |

At the target resolution, the planar reflection costs about 0.3 ms of GPU time (budget 2 ms, §13). The
16-light loop in the water and lantern shaders adds about 0.4 ms to the scene pass. The CPU light
selection is included in the frame time and is negligible. The whole frame is 4.3 ms, about 230 FPS.

2560×1440 (`--frames 1200 --no-ui`): fast state 9.15–9.23 ms (~109 FPS; reflection 0.80 ms, scene
6.1–6.5 ms, post 1.15–1.21 ms), slow state 19.5–20.0 ms (~50 FPS; reflection 1.4 ms, scene 12.1–12.7 ms,
post 2.0 ms). Post-processing, which does the same work in both states, doubles too, so this is the
clock-state effect noted since M3, not M6 work.

Over 2 minutes (`--frames 7200`), the simulation numbers match M5 exactly (the sim is deterministic and
M6 changes only rendering): 0 overlaps, spacing ratio 0.884–1.000, particles 4,874–5,127. The wave check
(CPU vs GPU 9.0e-7 m, mesh max 8.3 mm) and the flow check (1.2e-6 m/s) pass. Lights: 16 of 200
candidates active, chosen within 4.3–14.3 m at 10 s, and the first lantern left out was 0.1–0.6 m
farther than the last chosen one.

### Acceptance check (M6)
- Clean Release build (`--clean-first`) and Debug build: **0 warnings, 0 errors**. The Debug run, with
  `GL_CHECK` active and both CPU-vs-GPU checks, reported no GL errors. ✔
- Planar reflection pass with a clip plane: mirrored camera, `gl_ClipDistance[0]`, half-resolution HDR
  target, separable blur, and a distorted, vertically stretched lookup in the water. ✔
- `LightManager` with the 16 nearest flickering point lights affecting the water (specular) and the
  lanterns (diffuse): `[Lights] 16 active`. The panel's light section shows the selection. ✔
- **Every lantern has a wobbly vertical light streak under it**: see `docs/screenshots/m6.png`
  (reference shot at 10 s; compare with `assets/reference/Lantern-floating-Hawaii.jpg`),
  `docs/screenshots/m6_close.png` (follow camera), and `docs/screenshots/m6_ui.png` (with the panel).
  - Near lanterns: a column of broken horizontal bands below the float.
  - Mid and far lanterns: short vertical streaks.
  - City lights: thin vertical streaks under the shore.

  The streaks are weakest in the sun's glitter path (see the limits). ✔
- **Light streaks flicker together with their lantern**: the reflection is the same paper with the same
  per-frame glow, and the point light uses the same `lanternGlow()` value (see the limits for how this
  was checked). ✔
- 60+ FPS kept: ~230 FPS at 1280×720. ✔
- `--screenshot ... --frames N` exits with code 0; `--camera reference` selects the reference shot. ✔

## M7 — Ripple simulation (2026-11-13)

### What was done
A previous run had already written `src/sim/RippleSim.*` and the ripple shaders (`ripple_step`,
`ripple_splat`, `ripple_shift`, `ripple_downsample`, `ripple_view`, `common/ripple.glsl`) plus
`Params::Ripples` and the `rippleHeight` call in `water.vert`, but none of it was in the build or
the frame loop. This milestone kept that code, fixed what was wrong, and finished the wiring.

- **`sim::RippleSim`** (GPU 2D damped wave equation, §5.3):
  - 512×512 RG32F ping-pong (R = h, G = h_prev) over a 64 m × 64 m field.
  - Fixed-step update with CFL clamp: if `c·dt/dx > 0.5`, c is lowered (shown in the panel).
  - Absorbing border over the outer 16 texels.
  - Lantern splats: Gaussian bumps from vertical float motion (`−strength · vy · dt`).
  - Mouse / `--splat` splats: ray vs. y = 0, or a scripted drop at the field center.
  - Re-centering by whole texels when the point ahead of the camera drifts more than 8 m; content
    is shifted with `ripple_shift.frag`. A visible disc (fade center follows the camera continuously)
    stays inside the interior so a jump never changes the rendered surface.
  - One-frame-late 64×64 block-average readback via PBO + fence (waits in `--screenshot` mode).
  - Panel preview and `--ripple-check` / "Check re-center" (shift by 48 texels, compare full-res
    field and visible heights; exit code 5 on failure).
- **Water**: vertex height from `rippleHeight`; fragment normal from Gerstner + `rippleGradient`
  with texel-footprint AA. Wave-check probes force `uRippleEnabled = 0` so the M2 mesh check is
  unchanged.
- **Lantern buoyancy / tilt**: corner heights are wave + `RippleHeights::height` (0 when feed is off
  or the copy is not ready yet).
- **UI**: new **Ripples** section (open by default) with every parameter, the CFL readout, splat /
  recenter / readback stats, re-center check, and optional field preview. Performance shows ripple
  GPU time.
- **CLI**: `--no-ripples`, `--splat`, `--ripple-check`. Screenshot runs print a `[Ripples]` line
  (and `[RippleCheck]` when requested).
- **`Framebuffer`**: `glTexImage2D` external format now matches R / RG / RGBA sized formats (needed
  for RG32F / R16F / R32F). Full-field readback uses `GL_RG`.

### Decisions
- **Visible disc vs. square field.** The plan's "smooth fade at the field's edge" is a disc around a
  point that tracks the camera continuously. The square texture only jumps by whole cells. The disc
  radius leaves room for the largest jump plus the absorbing border, so a re-center never changes
  what you see (verified by `--ripple-check`: 0 error on 1257 visible points).
- **Splat polarity.** A float moving *down* raises the water (`amount = −strength · vy · dt`), like
  displaced volume. A mouse click is a depression (stone falling in).
- **Auto-splat for screenshots.** Interactive clicks need a window; `--splat` / `--ripple-check`
  drop a 0.15 m-deep Gaussian at the orbit target (high view) or `aheadDistance` ahead of a fly
  camera so rings land in frame. Capture ~2.5 s of sim time after the drop so rings have spread but
  not damped out.
- **Ripple GPU budget.** §13 allows 0.5 ms. At 1280×720 the smoothed timer is typically 0.4–0.6 ms
  (fast clock) and can read ~1 ms in the slow clock state noted since M3. No resolution cut was made;
  the field stays 512². The cost is mostly the step + downsample + PBO setup (independent of the
  framebuffer size).

### Deviations / known limits
- From high above, mouse rings are harder to see than at the reference grazing view (low Fresnel,
  dark water). The high-view screenshot still shows lantern wakes; the reference and UI shots show
  the mouse rings clearly.
- §7.2's scrolling noise detail normals are still not added (same as M2–M6).
- F5 reload of the new ripple shaders was not exercised interactively; they use the same
  `Shader::reload()` path as the others.

### Measurements (Apple M4, macOS, Release, hidden window, vsync off, reference camera)
| Run | Framebuffer | Avg frame time | FPS | GPU ripples | GPU scene | Notes |
|---|---|---|---|---|---|---|
| `--frames 150 --no-ui --splat` | 2560×1440 | 9.7 ms | ~103 | 0.42 ms | 6.1 ms | rings visible; max \|h\| ~0.69 m |
| `--frames 600 --window 640x360 --no-ui --splat` | 1280×720 | 4.9 ms | ~206 | 0.60 ms | 2.3 ms | target resolution |
| `--frames 300 --window 640x360 --no-ui --splat --ripple-check` | 1280×720 | 6.4 ms | ~156 | 0.72 ms | 2.3 ms | check frame included |
| `--frames 60 --window 640x360 --no-ui --no-ripples` | 1280×720 | 4.1 ms | ~245 | 0 | — | baseline |

Ripple check: **PASS** (Release and Debug), copy/exposed/visible error 0, 1257 points.
Wave check with ripples on: **PASS** (mesh max 7.1 mm). Lantern splats ~65–70 per frame near the
camera; mouse splat count 1 when `--splat` is used. Courant 0.080 (c = 1.2 m/s, max stable 7.5).

### Acceptance check (M7)
- Clean Release (`--clean-first`) and Debug builds: **0 warnings, 0 errors**. Debug run with
  `GL_CHECK` reported no GL errors. ✔
- GPU wave-equation field, lantern splats, mouse / `--splat` splats, absorbing edges, camera
  re-centering. ✔
- Water uses ripple height + normals; lanterns read the PBO copy for buoyancy (`feedLanterns`). ✔
- **Clicking / `--splat` makes rings that spread and fade**: see `docs/screenshots/m7.png` and
  `m7_ui.png` (~2.5 s after the drop). Bobbing lanterns leave wakes (69 lantern splats/frame). ✔
- **CFL shown in the panel**: Courant 0.080, green when under 0.5; c would be lowered if not. ✔
- **No seams on re-center**: `--ripple-check` PASS (0 error). ✔
- 60+ FPS kept: ~206 FPS at 1280×720. ✔
- `--screenshot ... --frames N` exits 0; `--camera reference` selects the reference shot. ✔

## M8 — Smoke, LOD, polish (2026-11-13)

### What was done
- **`fx::LodManager`**: each frame sorts lanterns by camera distance and assigns Near (default 40),
  Mid (80), and Far (the rest). Per-lantern weights blend over `Params::Lod::blendTime` (0.5 s) so
  changing tiers or the counts in the UI does not pop. Fire uses near+mid, smoke uses near only,
  far-tier glow uses far.
- **`fx::SmokeEmitter`** (§6.3): world-space wisps from the top opening of near-tier lanterns.
  Spawn rate `4/s × (1.3 − flicker)` (more smoke when the flame dips). Life 2–4 s, rise 0.15 m/s
  with drag toward the flow-field wind, curl-noise turbulence, size 0.05→0.4 m, alpha peak 0.08,
  warm grey (0.25, 0.22, 0.2). Drawn with normal alpha blending, sorted back to front.
- **Fire LOD**: near lanterns keep 60/s; mid lanterns use 15/s with `midSpriteScale` 1.8× bigger
  sprites. `Fire::maxLanterns` / `selectFade` removed — the LodManager owns selection and blending.
  Fire and smoke share the 20,000-particle pool; `ParticleSystem::update` is typed so each emitter
  only ages its own particles.
- **Far-tier glow billboards**: one additive disc at the candle height inside each far-weighted
  lantern, flicker-scaled via `lanternGlow()`. Included in the planar reflection (no soft-particle
  fade there). Soft-particle depth still used in the main pass.
- **Pass order** (§8 with the M5 paper split): paper far → fire → far glow → paper near → smoke.
  Smoke gets a second depth copy so soft fade sees the near paper.
- **ImGui**: new **LOD** and **Smoke** sections (open by default) with every parameter and a
  readout. Performance shows LOD tier counts and fire/smoke/glow sprite counts. Ripples starts
  collapsed so the new sections fit. Controls §10 were already complete from M7.
- **CLI**: `--no-smoke`. Screenshot runs print `[LOD]` and `[Smoke]` lines.

### Decisions
- **Shared pool, typed update.** One 20k pool for fire and smoke matches §6.1. Emitters call
  `update(dt, type, …)` so they cannot double-age each other's particles.
- **LOD weights are independent ramps**, not a single selected enum: during a near→mid blend both
  weights are non-zero for up to 0.5 s, and the fire rate is their weighted sum. Far glow uses
  `farWeight` the same way.
- **Smoke stays subtle** at the plan's max alpha 0.08. It reads as a thin wisp above near lanterns
  in the follow-camera view; from the reference shot it is mostly atmospheric.
- **Dummy 1×1 depth texture** for draws with soft fade off (reflection far glow), so Metal does
  not warn about an unloadable sampler on unit 0.

### Deviations / known limits
- Mid-tier count can briefly show `midCount = target+1` while a lantern is still blending out of
  mid toward far (both weights > 0). The target counts stay exact.
- §7.2's scrolling noise detail normals are still not added (same as M2–M7).
- F5 reload of the particle shader was not exercised interactively; it uses the same
  `Shader::reload()` path as the others.

### Measurements (Apple M4, macOS, Release, hidden window, vsync off, reference camera)
| Run | Framebuffer | Avg frame time | FPS | GPU scene | Notes |
|---|---|---|---|---|---|
| `--frames 600 --window 640x360 --no-ui` | 1280×720 | 4.43 ms | ~226 | 1.90 ms | fast clock |
| `--frames 1200 --window 640x360 --no-ui` | 1280×720 | 4.39 ms | ~228 | 1.96 ms | warm |
| `--frames 600 --window 640x360` (with ImGui) | 1280×720 | 4.37 ms | ~229 | — | panel shows LOD |

Default LOD at 10 s: near 40 / mid 80 / far 80. Particles: ~1,500 fire + ~190 smoke (vs. M7's
~5,000 fire with every lantern burning). Fire sim ~0.11 ms/frame, smoke ~0.03 ms, sprite upload
~0.03 ms. Draw calls 28 (M7 was 25: + far glow + smoke, and an extra depth blit before smoke).
Whole frame ~4.4 ms at the 1280×720 target — well under 16.6 ms / 60 FPS.

### Acceptance check (M8)
- Clean Release (`--clean-first`) and Debug builds: **0 warnings, 0 errors**. ✔
- Smoke wisps (world space, sorted), LOD tiers with 0.5 s blending, far-tier glow billboards. ✔
- ImGui panel covers §9 (LOD + Smoke added; other sections already present). Controls §10 unchanged. ✔
- **≥ 60 FPS at 1280×720 with 200 lanterns**: ~226–229 FPS; Performance panel shows FPS, LOD
  counts, and particle breakdown — see `docs/screenshots/m8_ui.png`. ✔
- Screenshots: `docs/screenshots/m8.png`, `m8_ui.png`, `m8_close.png`. ✔
- `--screenshot ... --frames N` exits 0; `--camera reference` selects the reference shot. ✔

## M9 — Deliverables (2026-11-13)

### What was done
- **`docs/report.md`**: the §12 report (overview, particles, fire/smoke, ocean/flow, rendering,
  performance table, side-by-side with the photo, limits / future work). Links the demo video and
  the milestone screenshots.
- **Demo video** `docs/demo.mp4`: 75 s, 1280×720, 30 fps, H.264 (~57 MB). Scripted by
  `DemoDirector` and recorded with `--demo <file.mp4>` (hidden window, RGB frames piped to
  `ffmpeg` on PATH). Timeline:
  - 0–12 s: reference shot, defaults, UI hidden
  - 12–25 s: slow fly-over (rise and move toward the horizon)
  - 25–35 s: four mouse-sized ripple splats ahead of the camera
  - 35–50 s: UI on; flame size → 2.2, curl strength → 0.7, wave amplitude scale → 2.5
  - 50–65 s: high camera with flow-arrow debug view (slow yaw)
  - 65–75 s: return to the reference shot
- **`docs/screenshots/m9.png`**: reference shot at 10 s, panel hidden, 1280×720.
- **CLI**: `--demo <file.mp4>` (needs `ffmpeg`). Screenshot flags unchanged.
- **`gfx::readFramebufferRgb`**: shared by PNG screenshots and the demo encoder (top-left RGB8).

### Decisions
- **Scripted `--demo` instead of a live screen recording.** Headless / CI-friendly and
  deterministic. This is narrower than the stretch “continuous PNG frame dump”; it only records
  the fixed M9 shot list. `ffmpeg` is a host tool, not a FetchContent dependency.
- **30 fps / 75 s / `--window 640x360`.** Retina gives a 1280×720 bitstream; 2250 frames finish in
  about 36 s wall time on this machine. CRF 20 keeps the file under ~60 MB.
- **Report performance table** re-measured at M9 with LOD on (fire+smoke stay near the near/mid
  budget even at 500 lanterns).

### Deviations / known limits
- `Params::demoUiFocus` is an ephemeral `--demo` hook so Fire / Flow / Waves stay on screen during
  the short 640×360 panel; interactive runs leave it at 0.
- Demo mode skips the particle-run stats block in the summary (those counters are screenshot-only).
- Stretch goals (hero canoe, wind, embers, burn-out, FFT ocean, general frame dump) were not
  started.

### Measurements (Apple M4, macOS, Release, hidden window, vsync off, 1280×720)
| Run | Avg frame | FPS | Notes |
|---|---|---|---|
| `--screenshot m9.png --frames 600 --camera reference --no-ui` | 4.4 ms | ~226 | warm |
| `--lanterns 50/100/200/500` warm (`--frames 600`) | 5.0 / 4.1 / 4.4 / 5.4 ms | ~201 / 246 / 229 / 184 | report table |
| `--demo docs/demo.mp4` (75 s encode) | 15.0 ms | ~67 | includes `glReadPixels` + ffmpeg pipe |

Demo summary: 4 mouse splats, 7 ripple recenters, 0 overlaps, spacing ratio min 0.91 (all lanterns).

### Acceptance check (M9)
- Clean Release (`--clean-first`): **0 warnings, 0 errors**. ✔
- Demo video 60–90 s with reference shot, fly-over, ripple clicks, UI param changes, flow arrows:
  `docs/demo.mp4` (75.0 s). Spot-checked frames at t ≈ 5 / 18 / 30 / 42 / 55 s. ✔
- `docs/report.md` with screenshots and the performance table. ✔
- `docs/screenshots/m9.png` saved; `--screenshot` / `--camera reference` still exit 0. ✔

## Fire polish — visible candle flames (2026-11-13)

### What changed
Near-tier flames in close-ups (`m8_close.png` era) read as a tiny white dot behind opaque paper.
This pass makes the candle fire the readable course topic again without breaking M9 checks.

- **Bigger teardrop**: near spawn 70/s, sprite diameter 0.17 (peak ×1.7), stretch 1.75, buoyancy 2.4,
  intensity 2.6, warmer HDR stops so the tip stays orange/red after ACES. Target visual height
  ≈ 0.3–0.4 of inner paper height (measured ~0.35–0.38 on `fire_close.png`).
- **Bottom-anchored fire sprites** (`particle.vert`): the stretched quad grows *up* from the wick so
  depth testing against the float/wax no longer clips away the lower half of the flame.
- **Containment uses a core radius** (`Fire::containmentCore`, default 0.15× diameter) instead of the
  full stretched sprite bound. Culls dropped from ~12 % of emitted to ≪ 1 % (typically 0–3 over 10 s
  at defaults; ~0.4 % across the 75 s demo including the flame-size UI sweep to 2.2×).
- **Soft-particle fade off for fire** (`softDistance = 0`): the float/candle depth was eating the base.
  Smoke still soft-fades.
- **Paper window**: base alpha 0.70, near-flame alpha 0.18, local spot boost, and a UV wax silhouette
  that dims emissive over the candle projection so the dark wax reads through without bleaching the
  whole panel.
- **Dark wax candle** mesh on the float (`LANTERN_MAT_CANDLE`, radius 0.085, top just under the wick).
- **Follow camera** distance 0.95 m (was 1.4 m) so flame + candle are checkable with `--camera lantern`.
- Mid-tier: 18/s, sprite scale 1.6× (still small bright points). Far tier unchanged.

### Measurements (Apple M4, Release, `--window 640x360 --no-ui`, reference, 600 frames)
| Lanterns | Alive (fire+smoke) | Avg frame | FPS | Culled (10 s) |
|---:|---:|---:|---:|---:|
| 50 | ~1,800 | 7.3 ms | ~138 | 3 |
| 100 | ~2,220 | 4.2 ms | ~236 | 3 |
| 200 | ~2,400 | 4.6 ms | ~218 | 1 |
| 500 | ~2,420 | 5.7 ms | ~176 | 0 |

`--wave-check` and `--ripple-check` still PASS. Demo regenerated: `docs/demo.mp4` (75.0 s).
Screenshots: `docs/screenshots/m9.png`, `docs/screenshots/fire_close.png`. Report §3 / §6 updated.

## Ocean realism — Step 1: rough water reflections (2026-11-13)

Spec: `docs/research/ocean_realism.md` §3 Step 1. Goal: remove the thin bright orange contour
lines caused by a perfect-mirror sky reflection of the horizon band.

### What changed
- **`gerstnerNormalVariance`** (`waves.glsl`): same analytic normal as before, plus filtered slope
  variance σ² ≈ Σ ½(k A)² for waves the footprint AA removes (Bruneton: lost detail → roughness).
- **Per-pixel σ²** in `water.frag`: `base + scale · filtered + distance · viewDist` (clamped). Detail
  normals (Step 2) will add into the same term later.
- **Rough sky reflection** (`skyColorRough` in `lighting.glsl`): Vogel disk of `skyBase` samples
  around a centered `skyColor`, with a minimum cone so even near resolved waves cannot mirror the
  sky’s thin bright band as a hard edge; blends toward horizon/`lifted` sky with roughness.
- **GGX sun glitter** (`sunSpecularGGX`): replaces Blinn-Phong on the water; α² ≈ 2 σ², plus a soft
  secondary glow so the sun leaves a wide path. Roughness-aware Schlick Fresnel flattens grazing.
- **Planar reflection mipmaps**: after the separable blur, `glGenerateMipmap` +
  `GL_LINEAR_MIPMAP_LINEAR`; water samples with `textureLod(..., mipScale · √σ²)` so far streaks soften.
- **Params / UI** (`Params::Rendering`, Rendering → Water roughness): `slopeVarianceBase` (0.012),
  `slopeVarianceScale` (1.5), `slopeVarianceDistance` (6e-5 /m), `skyRoughScale` (22),
  `reflectionMipScale` (24). Look only — CPU buoyancy / `--wave-check` unchanged.

### Measurements (Apple M4, Release, hidden window, vsync off, reference, 1280×720)
| Run | Avg frame | FPS | Notes |
|---|---:|---:|---|
| `--frames 600 --window 640x360 --no-ui` (200 lanterns) | 7.15 ms | ~140 | warm |
| `--frames 1200 --window 640x360 --no-ui` | 5.89 ms | ~170 | warm |
| `--wave-check` (60 frames) | — | — | **PASS** (CPU vs GPU 7.6e-7 m, mesh max 7.1 mm) |
| `--splat --ripple-check` (300 frames) | 5.93 ms | ~168 | **PASS** (0 visible error) |

≥ 60 FPS kept (~140–170 at defaults). Contour-line energy in the mid-water band dropped sharply
(before → after vertical gradient p95 ≈ 67 → 22 on the reference shot).

### Screenshots
- Before: `docs/screenshots/ocean_before.png`, `ocean_before_high.png` (elevated view toward horizon)
- After Step 1: `docs/screenshots/ocean_step1.png`, `ocean_step1_high.png`

### Accept (Step 1)
- Thin orange contour lines gone in the reference shot; reflections soft/continuous. ✔
- Sun glitter path widened; lantern streaks remain vertical, softer with distance. ✔
- `--wave-check` / `--ripple-check` PASS; no warnings; Params + ImGui controls. ✔
- Steps 2–5 not started (more waves / detail normals, horizon fill, lighting polish, FFT).

## Ocean realism — Step 2: more random waves + detail normals (2026-11-13)

Spec: `docs/research/ocean_realism.md` §3 Step 2. Goal: break the regular parallel Gerstner
crests and add small-scale surface detail without changing buoyancy / `--wave-check`.

### What changed
- **Wave cap 16 → 32** (`WaveBlock` / `MAX_WAVES`). Default count **28**.
- **JONSWAP amplitudes** (`WaveModel::generate`): wavelengths log-uniform in 0.3–30 m; A = √(2 S(ω) Δω)
  with peak from U10 (`windSpeed`, default 6.5 m/s), γ = 3.3, `spectrumScale`. Short waves
  (λ ≲ 1.5 m) are amplitude-tapered so their slope does not dominate resolved normals (detail
  normals cover that band). Soft min/max amplitude clamps remain.
- **Direction spread ±85°** with **cos² rejection** toward the wind (was uniform ±35°).
- **Σ Q k A ≤ 0.6** (`kMaxSteepnessSum`); default set measures **0.379**.
- **Detail normals**: 256² RG16F tileable slope map baked once at startup (sum of integer-k
  sinusoids, Phillips-like amplitudes). Three scrolling layers in `water.frag`, footprint- and
  distance-faded; lost slope variance adds into σ² (Step 1). Look only — not on the CPU.
- **Params / UI** (Waves): wind speed, JONSWAP γ, spectrum scale; Detail normals subtree
  (strength, scales, speeds, angles, fade, variance).

### Measurements (Apple M4, Release, hidden window, vsync off, reference, 1280×720)
| Run | Avg frame | FPS | Notes |
|---|---:|---:|---|
| `--frames 1200 --window 640x360 --no-ui` (200 lanterns) | 7.74 ms | **~129** | warm |
| `--frames 600` reference / high screenshots | 8.1 / 8.7 ms | ~124 / ~115 | |
| `--wave-check` (60 frames) | — | — | **PASS** (CPU vs GPU 7.3e-7 m, mesh max 5.3 mm) |
| `--splat --ripple-check` (300 frames) | 8.70 ms | ~115 | **PASS** (visible error ~6e-7 m) |

Crest regularity (mid-water strip): row autocorrelation peak **0.92 → 0.54**, vertical FFT
peakiness **102 → 33** (before Step 2 → after), so the old repeating parallel crests are gone.

### Screenshots
- After Step 2: `docs/screenshots/ocean_step2.png`, `ocean_step2_high.png`
- Compare with `ocean_before*.png`, `ocean_step1*.png`, and `assets/reference/Lantern-floating-Hawaii.jpg`

### Accept (Step 2)
- No repeated parallel crests from the reference camera or high horizon view; surface random at
  multiple scales (Gerstner spectrum + scrolling detail). ✔
- `--wave-check` / `--ripple-check` PASS; ≥ 60 FPS (~129 at defaults); Params + ImGui. ✔
- Steps 3–5 not started (horizon fill, lighting polish, FFT).

## Ocean realism — Step 3: ocean reaches the horizon (2026-11-13)

Spec: `docs/research/ocean_realism.md` §3 Step 3. Goal: remove the visible edge where the
finite water mesh ends before the geometric horizon.

### What changed
- **Far-water pass** (`shaders/far_water.frag` + `sky.vert`, after the Gerstner mesh): fullscreen
  ray ∩ y = 0 for pixels below the geometric horizon that the mesh did not cover; shades with
  Gerstner normals + roughness only (no displacement); writes plane depth. Option (a) from the
  research note.
- **Mesh edge fade**: over the last 20% of `waterHalfSize` (`meshEdgeFadeStart = 0.80`), the mesh
  color blends toward the same flat-plane far shade so the displaced outer ring does not leave a
  hard ring against the fill.
- **Sky below horizon**: `sky.frag` uses a cheap Fresnel/horizon-fog match to far water (no `dFdx`
  in divergent branches — that hung the Metal GL driver). The far-water pass does the real shading
  for uncovered pixels.
- **Aerial perspective**: shared `shadeOceanSurface` in `common/water_shade.glsl` adds a horizon
  elevation fog (last few degrees of view angle → sky horizon color) on top of the existing
  exponential fog, so the sea melts into the sky like the reference photo.
- **Params / UI** (Rendering → Horizon fill): `farWater`, `meshEdgeFadeStart`, `horizonFogStrength`
  (0.85), `horizonFogAngleDeg` (4°).

### Measurements (Apple M4, Release, hidden window, vsync off, reference, 1280×720)
| Run | Avg frame | FPS | Notes |
|---|---:|---:|---|
| `--screenshot … --frames 1200 --window 640x360 --no-ui` (200 lanterns) | 8.49 ms | **~118** | warm |
| `--screenshot … --frames 600` reference / high | 9.21 / 9.54 ms | ~109 / ~105 | |
| `--screenshot … --wave-check` (60 frames) | 9.80 ms | ~102 | **PASS** (CPU vs GPU 7.7e-7 m, mesh max 5.4 mm) |
| `--screenshot … --splat --ripple-check` (300 frames) | 8.74 ms | ~114 | **PASS** (0 visible error) |

Horizon continuity (open-water strip left of the sun, reference camera): step 2 dropped
L ≈ 195 → 94 over ~5 rows at the sea/sky join; step 3 fades L ≈ 201 → 140 over ~40 rows.
High view: the bright sky-through-gap band at the old mesh edge is gone (row-220 open-water
L ≈ 248 → ≈ 33, continuous dark far water). Draw calls 29 (+1 far-water pass).

### Screenshots
- After Step 3: `docs/screenshots/ocean_step3.png`, `ocean_step3_high.png`
- Compare with `ocean_before*.png`, `ocean_step2*.png`, and `assets/reference/Lantern-floating-Hawaii.jpg`

### Accept (Step 3)
- No line, gap, or color step where sea meets sky from the reference camera; high view no longer
  shows the mesh ending before the horizon; soft glowing horizon blend. ✔
- `--wave-check` / `--ripple-check` PASS; ≥ 60 FPS (**~118** at defaults); Params + ImGui. ✔

## Ocean realism — Step 4: lighting details that sell "real water" (2026-11-13)

Spec: `docs/research/ocean_realism.md` §3 Step 4. Goal: crest subsurface glow, view-dependent
deep color, and specular anti-aliasing so single-pixel glitter does not flicker.

### What changed
- **Crest SSS** (`crestSubsurface` in `common/water_shade.glsl`): warm/teal transmission on wave
  faces that point away from the camera while the view looks toward the sun, with a wrap term on
  the shadowed side of a swell and a boost from displaced crest height. Weighted by `(1 − fresnel)`
  so it lives in the water body, not the mirror. Used by the Gerstner mesh and the far-water pass.
- **View-dependent deep color** (`oceanDeepColor`): mixes toward a lighter teal-green nadir color
  when looking steeply down near the camera; fades out with distance so the horizon stays dark.
- **Specular AA**: screen-space `dFdx/dFdy(n)` variance adds into σ² (clamped); GGX and lantern
  Blinn-Phong peaks are capped by α² / roughness so unresolved facets cannot sparkle. Far-water
  evaluates the derivative term *before* `discard` (same Metal-GL rule as Step 3).
- **Params / UI** (Rendering → Water lighting): SSS color/strength/powers, deep nadir color/mix/
  power/fade, specular AA scale/clamp.

### Measurements (Apple M4, Release, hidden window, vsync off, reference, 1280×720)
| Run | Avg frame | FPS | Notes |
|---|---:|---:|---|
| `--screenshot … --frames 1200 --window 640x360 --no-ui` (200 lanterns) | 9.44 ms | **~106** | warm |
| `--screenshot … --frames 600` reference / high | 9.36 / 10.04 ms | ~107 / ~100 | |
| `--screenshot … --wave-check` (60 frames) | — | — | **PASS** (CPU vs GPU 7.7e-7 m, mesh max 5.4 mm) |
| `--screenshot … --splat --ripple-check` (300 frames) | — | — | **PASS** (0 visible error) |

Near-camera nadir strip (reference): step 3 RGB ≈ (51, 38, 39) → step 4 ≈ (50, 48, 43) (lighter /
greener looking down). Consecutive-frame sparkle flips in the mid-water band are almost all
clustered wave/lantern motion; isolated single-pixel flips stay low (~50 / ~180k samples).

### Screenshots
- After Step 4: `docs/screenshots/ocean_step4.png`, `ocean_step4_high.png`
- Final after set: `ocean_after.png`, `ocean_after_high.png` (same as step 4); `m9.png` refreshed
- Compare with `ocean_before*.png`, `ocean_step3*.png`, and `assets/reference/Lantern-floating-Hawaii.jpg`

### Accept (Step 4)
- Near waves show a subtle warm/teal crest glow against the sunset; looking down near the camera
  reads greener/lighter; no single-pixel sparkle flicker in motion. ✔
- `--wave-check` / `--ripple-check` PASS; ≥ 60 FPS (**~106** at defaults); Params + ImGui. ✔
- Step 5 (FFT) not started.

## Ocean realism — post–Steps 1–4 review polish (2026-11-13)

Review against `assets/reference/Lantern-floating-Hawaii.jpg`, `ocean_before.png`, and
`ocean_step1`/`step2`/`step4` screenshots. Goal: fix the six regressions from Steps 1–4 without
bringing back thin contour lines or a mesh edge before the horizon.

### Causes and fixes
1. **Stripes / blocky waffle (Step 2):** axis-aligned UV on the 256² detail map lined layers up; Vogel
   sky-sample disk also tiled in bright reflections. Fix: rotate each detail layer’s UV + slopes,
   `GL_LINEAR_MIPMAP_LINEAR` + `glGenerateMipmap` + anisotropic filtering
   (`GL_EXT_texture_filter_anisotropic`), `textureGrad`, non-integer scale ratios / large relative
   angles, much lower strength; **detail normals off by default** (UI can re-enable). Per-pixel
   rotate the Vogel disk; skip it when roughness is tiny. Calm the Gerstner set (λ 0.6–14 m,
   U10 4.5, spectrum 0.55, max A 0.09) so short waves no longer alias into a grid.
2. **Muddy mauve water (Step 1):** `skyRoughScale≈22` with σ≈0.1 made a huge cone that averaged the
   warm horizon into every pixel; wide horizon fog (9°) then flooded mid-frame with `skyFogColor`.
   Fix: lower σ² / skyRoughScale, steeper water Fresnel, look-down body bias, dim mid-distance sky
   reflection, narrow horizon fog (3.5°) with a lifted/dimmed fog color. Open-water left-near RGB
   ≈ (22,17,27) (navy-ish; before was (9,17,29)).
3. **Faint lantern streaks (Step 1):** isotropic `textureLod` mip washed planar reflections.
   Fix: anisotropic multi-tap along screen Y (roughness stretches, does not dim), higher
   `distortV`/`blurV`/`strength`/`minFresnel`, lower across-mip scale.
4. **Missing sun glitter path:** GGX diluted under high σ². Fix: cap σ² for the sun lobe, stronger
   glow, soft anisotropic path under the sun on the mean plane.
5. **Near/far seam + swell wall + horizon line:** Fresnel cliff on swell faces + hot mid fog; 30 m
   swell read as a wall from 3 m up; bright 1 px horizon. Fix: blend geometric Fresnel toward
   flat-water Fresnel, gentler swell, wide mesh-edge fade (start 0.50), sky horizon haze, dimmed
   fog color.
6. **High view looked straight down:** `highPitchDeg` was −65°. Now −20° at ~44 m up (distance 130 m,
   target −90 m) so the horizon sits in the top third.

### Screenshots (honest)
- `ocean_fix.png` (reference): dark navy troughs in open near water; warm sky mainly on reflective
  faces and toward the horizon; sun glitter column restored; lantern streaks longer/brighter than
  step 4 (best under near/mid lanterns; still shorter than the photo’s ideal). No Step-2 waffle
  with detail normals off. A residual soft dark/warm transition remains where view elevation
  changes across gentle swells — much milder than step 3’s hard mid-frame seam. Horizon join is
  softer; a faint bright hairline can still flash left of the sun on some frames.
- `ocean_fix_high.png`: looks toward the horizon from ~44 m (not nadir); continuous water to the
  sky; glitter path visible; lantern streaks weaker at this range.
- `ocean_fix_close.png`: low follow-lantern camera; near water dark; local reflection smear under
  the hero lantern; mid water still picks up warm sky.
- Finals: `ocean_after.png` / `ocean_after_high.png` (= fix shots); `m9.png` refreshed.

### Measurements (Apple M4, Release, hidden, vsync off, 1280×720, 200 lanterns)
| Run | Avg frame | FPS | Notes |
|---|---:|---:|---|
| `--frames 1200 --window 640x360 --no-ui` | 9.89 ms | **~101** | warm |
| `--wave-check` (60 frames) | — | — | **PASS** (CPU vs GPU 3.6e-7 m, mesh max 2.5 mm) |
| `--splat --ripple-check` (300 frames) | — | — | **PASS** (0 visible error) |

Stripe energy (mid-water vertical grad): step 2 ≈ 28 → fix ≈ 1.7 (before ≈ 6.4). Contour-line
look from Step 1 remains gone (rough sky still on). Step 5 (FFT) not started.

## Ocean realism — Step 6: iWave click ripples (2026-11-13)

Spec: `docs/research/ocean_realism.md` §3 Step 6. Goal: replace the jelly-like non-dispersive
wave-equation rings with Tessendorf iWave so a click makes a train of thin concentric rings.

### What changed
- **`sim::RippleSim` / `ripple_step.frag`**: Tessendorf iWave update
  `h_new = (h·(2−αΔt) − h_prev − gΔt²·(G∗h)) / (1+αΔt)` with a precomputed **13×13** vertical-
  derivative kernel (Bessel \(J_0\) integral, \(G_{00}=1\)), optional **capillary** term in the
  kernel, reflection-symmetric convolution in the fragment shader. Gravity is applied as
  `(g / cellSize)·dt²` so SI gravity matches grid-unit \(G\).
- **Field**: **32 m / 512²** (6.25 cm texels) instead of 64 m / 12.5 cm — finer rings near the
  camera. Ahead / re-center / fade defaults scaled down with the field.
- **Splats**: narrow (σ ≈ 0.09 m), shallow (≈ 3 cm), applied as a **velocity impulse**
  (`h += δv·dt`) over `impulseSteps` (default 2), not a height jump. Lantern bob splats likewise
  use velocity. `--splat` / demo clicks aim at the field fade center (orbit target is outside the
  32 m field from the high camera).
- **Water**: ripple slope faded by texel-footprint AA contributes the lost variance into σ²
  (Step 1 path).
- **Params / ImGui (Ripples)**: `gravity`, `alpha`, `capillaryLength`, `impulseSteps`, tighter
  mouse/lantern splat defaults; soft `ω_max·dt` readout replaces the old Courant/c speed limit.
- **`--ripple-check` tolerance** unchanged (1e-6 m); shift path unchanged → still 0 error.

### Accept (Step 6)
- Click → spreading **train of concentric rings**; outer rings move farther with time; center
  settles over a few seconds; not one bouncing blob. Height-field radial profiles at 0.3 / 1 / 2 s
  show multiple signed peaks moving outward. ✔
- Frame sequence: `docs/screenshots/ripple_after_0.3s.png`, `ripple_after_1s.png`,
  `ripple_after_2s.png` (reference camera, `--splat`). ✔
- Lanterns near the disturbance still bob via readback. ✔
- `--wave-check` / `--ripple-check` PASS; ≥ 60 FPS; Params + ImGui; no TODOs. ✔

### Screenshots
- After Step 6: `docs/screenshots/ocean_step6.png`, `ocean_step6_high.png`
- Ripple sequence: `ripple_after_*.png`
- Final after set: `ocean_after.png`, `ocean_after_high.png` (= step 6); `m9.png` refreshed

### Measurements (Apple M4, Release, hidden, vsync off, 1280×720, 200 lanterns)
| Run | Avg frame | FPS | Notes |
|---|---:|---:|---|
| `--frames 1200 --window 640x360 --no-ui` | 10.36 ms | **~97** | warm; ripple GPU ≈ 1.0 ms |
| `--wave-check` (60 frames) | — | — | **PASS** (CPU vs GPU 3.6e-7 m, mesh max 2.5 mm) |
| `--splat --ripple-check` (300 frames) | 10.19 ms | ~98 | **PASS** (0 visible error, 1257 pts) |

Step 5 (FFT) not started.

## Ocean realism — post-fix2 review polish (2026-11-13)

Review of `ocean_fix.png` / `ocean_fix_high.png` vs `assets/reference/Lantern-floating-Hawaii.jpg`.
Keep navy water, sun glitter path, and vertical lantern streaks from the prior polish; fix four
remaining artifacts.

### Causes and fixes
1. **Ghost copies / horizontal bands:** anisotropic planar blur used 4 widely spaced taps
   (`stepY ≈ aniso·0.011`), so shore lights resolved as separate rows. Fix: **6 denser taps** with
   interleaved-gradient-noise jitter + slight axis rotation, higher along-streak mip
   (`mipAlong` grows with σ and distance), shorter FBO `blurV` (8→1.8). City-light bright-pixel
   ghosts in the high crop: **427 → ~0–3**.
2. **Streaks too long / detached:** `distortV=0.58` and uncapped 1/dist streak reach let
   bottom-of-frame water pull mid-frame lanterns downward. Fix: `distortV=0.09`, tilt clamp,
   **hard-capped streak half-length** (~0.012 UV, ~1.5–3 lantern heights), Gaussian tap weights.
   Detached lower-third columns: **3 → 0**. Bright ghost peaks far below lanterns removed.
3. **Dark blob patches:** hard `w < 0.08` Vogel skip, steep Fresnel (`pow 6.5`), and strong
   look-down crush (`×0.06`) made swell faces into sharp dark/warm cells. Fix: continuous Vogel
   blend, `fresnelWater` pow 5.0, heavy Fflat bias (0.88), milder look-down (`×0.42`), softer sun
   glitter-path edge. RGB profiles through the old blob region are continuous gradients.
4. **Too glassy:** detail normals were off. Fix: re-enable at low strength (0.011) with the
   existing rotation/mip/aniso anti-tiling, plus **look-only short Gerstner micro-ripples**
   (4 diverse dirs) that feed faded variance into σ². Stripe energy stays ~1.7 (step 2 was ~28).

Kept from prior polish: navy troughs, sun glitter column, horizon fill, iWave ripples.

### Screenshots (honest)
- `ocean_fix2.png` (reference): navy open water, glitter path, short wobbly lantern streaks under
  near/mid lanterns (not columns to the screen bottom). Shore-light reflections no longer form
  discrete horizontal rows. Micro-ripples break the old mirror faces; stripe/waffle look from
  Step 2 has not returned. A soft dark→warm falloff still follows large swells beside the sun
  path (much less “puddle-edged” than `ocean_fix`).
- `ocean_fix2_high.png`: horizon in view; shore-light ghost rows gone (soft glow remains);
  lantern streaks are short dotted/wobbly segments; near water shows micro-ripple breakup of the
  glitter path edge.
- `ocean_fix2_close.png`: hero lantern with a short local reflection smear; near water darker
  navy with visible small-scale normal detail; no orphan full-height streak columns.
- Finals: `ocean_after.png` / `ocean_after_high.png` (= fix2); `m9.png` refreshed.

### Measurements (Apple M4, Release, hidden, vsync off, 1280×720, 200 lanterns)
| Run | Avg frame | FPS | Notes |
|---|---:|---:|---|
| `--screenshot … --frames 600` (fix2 ref) | 11.05 ms | **~90** | warm |
| `--screenshot … --frames 1200` | ~11–17 ms | **~90 / throttled ~57** | clock state varies; warm ≥60 |
| `--wave-check` (60 frames) | — | — | **PASS** (CPU vs GPU 3.6e-7 m, mesh max 2.5 mm) |
| `--splat --ripple-check` (300 frames) | — | — | **PASS** (0 visible error, 1257 pts) |

Step 5 (FFT) not started.


## Ocean realism — fix3: dispersive wave motion + leftover artifacts (2026-11-13)

Review of `ocean_fix2*.png` vs `assets/reference/Lantern-floating-Hawaii.jpg`. Keep navy
water, short lantern streaks, sun glitter path, no contour/waffle regressions, horizon fill,
and iWave ripples. Fix the "floating oil" rigid scroll and three leftover artifacts.

### Causes and fixes
1. **Oil / sliding sheet (Problem 1):** detail normals were one static RG16F tile scrolled at
   0.018–0.061 m/s — a rigid translating pattern. Replace with a **looping Tessendorf slope
   array** (`GL_TEXTURE_2D_ARRAY`, 128² × 48 layers, T = 10 s): each mode uses ω = √(gk)
   (+ capillary), quantized to 2π/T so the loop is seamless; shader blends neighbouring layers
   by time at two rotated non-integer UV scales (no UV scroll). Bake is high-pass (λ ≈ 0.06–1.4 m)
   so long modes do not blotch from the high camera. Procedural micro-ripples in `water.frag`
   also use ω = √(gk) (was ~3–4× too slow; reverse-wind terms weakened).
2. **Gerstner pointedness:** steepness Q default 0.58 (still auto-clamped Σ Q k A ≤ 0.6);
   spectrum scale ~0.62 → measured sum(Q k A) ≈ 0.24.
3. **Viscous sheen:** `slopeVarianceBase` lowered to 0.0006; near-camera soft sun path / sky-halo
   wash killed so glitter comes from GGX on real ripple normals.
4. **Horizon bands / blobs / near sun smear (Problem 2):** earlier mesh→far fade (start 0.38),
   wider horizon fog, stronger distance σ²; heavier Fresnel flat bias; near-sun sky reflection
   dimmed so the lower-left diagonal wash is not a smooth gold disc.
5. **CLI:** `--series <prefix> --series-times 0,0.1,0.2,0.5` saves `prefix_t0.png`, `_t01.png`, …

### Screenshots (honest)
- `ocean_fix3.png` (reference): navy open water, sun glitter column, short lantern streaks.
  Near-camera lower-left sun wash is clearly dimmer than `ocean_fix2` (LL mean luminance
  ~40 vs ~68; bright fraction down). Small-scale normals evolve (see motion_*). A soft
  dark→warm falloff can still follow large swells beside the glitter path; not a hard puddle
  edge. No Step-2 waffle / contour-line return in this view.
- `ocean_fix3_high.png`: horizon in view; far horizontal band energy matches fix2 (~2.6);
  short lantern streaks; lower-left smear reduced (~30 vs ~59 mean lum). High-pass detail +
  early far fade reduce blotchy patches vs fix2; a faint residual mottling can still appear
  in dark near water under this angle.
- `ocean_fix3_close.png`: hero lantern with a short local reflection smear; near water darker
  navy with visible small-scale normal chop; no orphan full-height streak columns.
- `motion_t0.png` / `motion_t01.png` / `motion_t02.png` / `motion_t05.png`: same reference
  camera at t ≈ 0 / 0.1 / 0.2 / 0.5 s. Open-water crop mean |ΔRGB| ≈ 15 (0.1 s) and ≈ 29
  (0.5 s) — ripples change shape, not a rigid translate.
- Finals: `ocean_after.png` / `ocean_after_high.png` (= fix3); `m9.png` refreshed.

### Measurements (Apple M4, Release, hidden, vsync off, 1280×720, 200 lanterns)
| Run | Avg frame | FPS | Notes |
|---|---:|---:|---|
| `--screenshot … --frames 600` (fix3 ref) | 10.2 ms | **~98** | warm |
| `--screenshot … --frames 1200` | ~16 ms | **~62** | throttled clock; still ≥60 |
| `--wave-check` (60 frames) | — | — | **PASS** (CPU vs GPU ~3.7e-7 m, mesh max ~2.8 mm) |
| `--splat --ripple-check` (300 frames) | — | — | **PASS** (0 visible error, 1257 pts) |

Kept from prior polish: navy troughs, short lantern streaks, glitter path, horizon fill, iWave.
Step 5 (full FFT displacement) not started.

## Web port — Step 1: the renderer in the browser (2026-12-06)

### What changed
- Emscripten 7.0.3 build of the unchanged renderer (`emcmake cmake -B build-web`), WebGL 2 through
  the contrib.glfw3 port. The desktop target is untouched apart from the shared changes below.
- `src/gfx/GLPlatform.*` holds the GL calls that differ (extensions, readback, point size, wireframe,
  timers, shader dialect); `App.cpp` branches on `gfx::kWebGL` for the loop, window hints and swap;
  `src/platform/web/glad/gl.h` stands in for GLAD. Shaders are converted at load time: only the version line changes, plus the precision
  declarations and (for `gl_ClipDistance`) the ANGLE clip-distance extension.
- `App::run()` now sets up a `RunLoop` and calls `App::frame()` per iteration, so the browser can
  drive one frame per animation frame.
- Shared changes that leave desktop output identical: screenshots read RGBA and drop alpha (GL ES only
  guarantees RGBA reads), `glDrawBuffers(1, &none)` replaces `glDrawBuffer`, and the particle pass's
  1×1 far-depth texture is uploaded as `UNSIGNED_INT` instead of `FLOAT`.

### Decisions
- Use the WebGL 2 extensions that match desktop behavior exactly (`WEBGL_clip_cull_distance`,
  `EXT_depth_clamp`, float targets/blending/filtering) and refuse to start without them, rather than
  approximating clipping or depth clamping in shaders.
- No client-side wait in the web build's ripple readback (WebGL 2's maximum timeout is 0).

### Measurements (Apple M4, Chrome in the Claude desktop browser pane, hidden page)
Same command line on both sides (`--screenshot … --frames 120 --window 640x360 --no-ui`, 1280×720
framebuffer); per-pixel max channel difference, native vs browser:

| View | mean | > 8 levels | > 32 levels | max |
|---|---|---|---|---|
| reference | 0.162 (0.163 on a re-run) | 0.286 % | 0.042 % | 187 |
| lantern | 0.043 | 0.049 % | 0.007 % | 147 |
| high | 0.140 | 0.286 % | 0.026 % | 193 |
| reference + flow arrows + trails | 0.162 | 0.287 % | 0.043 % | 192 |

The large single-pixel differences sit on the shoreline's point-sprite city lights; side by side the
images look the same. In the browser, `--ripple-check`, `--wave-check` and `--flow-check` all PASS
(wave CPU vs GPU 3.67e-07 m, flow 8.36e-07 m/s).

### Known limits
- Chrome logs a readback performance warning every frame ("READ-usage buffer was written, then
  fenced, but written again before being read back"). Readback works (the ripple summary reports
  read heights); the fast path it mentions is not used yet.
- An automated click with no time between press and release does not reach the ImGui panel; a
  250 ms press does. Not tested by hand with a real mouse.
- Frame rate in the browser was not measured: the page ran hidden, where the browser throttles it.
- Only Chrome on this Mac was tested.

## Web port — Step 2: the site shell and Pages deploy (2026-12-06)

### What changed
- `web/`: a static React 19 + TypeScript (strict) site built with Vite 8, three pages under a
  `HashRouter` (live render, journey, references), arrow-key page navigation, and the four palette
  colors as CSS variables. Journey and references are placeholders for steps 4 and 5.
- The live page runs the unchanged WebAssembly renderer from step 1. `web/src/renderer/renderer.ts`
  loads it once per visit and tracks loading / running / paused / unsupported / error / stopped /
  context-lost; `RendererStage` stays mounted for the whole site and only pauses the main loop when
  another page is shown.
- Renderer side, web only (`src/platform/PageHooks.*`, no-ops on desktop): `--canvas-container`
  (rejected on desktop, with a ctest), an exit notice to the page (`Module.onLanternsExit`), exported
  pause/resume, and a browser key callback that lets Tab leave the canvas. On the web the window gets
  no title, because the GLFW port would otherwise overwrite the page title.
- `.github/workflows/pages.yml`: builds Emscripten 7.0.3 + the site on pull requests; a push to
  `master` also deploys to GitHub Pages. Actions are pinned by commit SHA; only the deploy job gets
  `pages: write` and `id-token: write`.

### Decisions
- Keep Emscripten's plain (non-modular) output and the step-1 test page: the site sets
  `window.Module` and adds the script tag itself, so one build serves both.
- The GLFW port listens for keys on the whole document. A document listener added before it stops
  keydown events whose target is not the canvas, so typing and Space on site controls never reach
  the scene; clicking the canvas focuses it (the port alone misses this once focus has been on another
  element).
- Text is blue on cream or cream on blue only (5.0:1); mist and sky are used for borders, because
  blue on mist is 4.1:1, below WCAG AA for body text.
- The header and the canvas frame use `--palette-blue-deep` (20 % palette blue in black), the one
  shade outside the four colors, chosen by the user because the palette blue bar stood out against
  the dark scene. At the user's request the live page's header is see-through: it floats over the
  scene and fades from 70 % to 25 % of that shade, and its empty parts pass clicks to the scene. The
  page sends its height to the renderer (`lanterns_set_ui_top_inset`), which starts the ImGui
  toolbar and panel below it. That inset is 0 on desktop: scene renders stay md5-identical to master.
  With the UI on, master itself differs between runs in the frame-rate counter, and that counter is
  the only region that differs.

### Verified (Chrome in the Claude desktop browser pane, Apple M4)
- Built site served from a subpath (`/lantern-floating-hawaii/`) like Pages: the renderer starts and
  draws; the canvas follows its container at 2× device pixels and on viewport changes (1024, 900 and
  375 px wide).
- Leaving the live page pauses the loop (0 animation-frame requests in 1.5 s; about 30 before and
  after); returning resumes it without loading the module again. Leaving while the module is still
  loading: 2 frames run before the pause takes hold, then none.
- Keyboard: arrows change pages when the canvas does not have focus and do not when it does; Tab
  leaves the canvas.
- States shown: load error (renderer script missing), context lost (`WEBGL_lose_context`). On the
  test page: exit codes 0 (screenshot run), 2 (`--bogus`), 1 (`--canvas-container` matching nothing).
- Native: build, all ctests, and md5-identical renders before/after (see the PR).

### Not checked
- The deploy itself (Pages is not enabled yet), other browsers, a real phone, and the unsupported
  state (no browser without WebGL 2 was available). On a narrow screen the renderer's own ImGui
  toolbar is wider than the canvas.

## Web port — Step 3: the parameter schema and the page's settings panel (2026-12-06)

### What changed
- `src/ui/ParamSchema.*`: one table of every panel setting (287 entries): id (its `Params` path),
  section, group, label, kind, range, display format, logarithmic flag, and whether the web page shows
  it. Each row's field accessor only compiles if the field has the row's C++ type. The table was
  generated once from the ImGui calls in `DebugUI.cpp`, so labels, ranges and formats are the ones the
  panel already had. The four desktop-only views (wave markers, reflection and ripple texture
  previews, vsync) stay out of the web schema.
- `DebugUI.cpp` now draws its controls from the table: `edit(field)` looks up the field's entry by
  its address and draws the slider, checkbox, color or seed field it describes. The cross-field rules
  (life max ≥ life min and so on) moved to `ui::keep*Ordered`, which both panels apply.
- Web bridge (`src/platform/PageHooks.*`, no-ops on desktop): `lanterns_get_schema`,
  `lanterns_get_values`, `lanterns_set_number`, `lanterns_set_color`, `lanterns_reset_section`,
  `lanterns_action` (camera presets, camera mode, respawn). Writes are checked against the table and
  refused (status code plus a stderr message) when the id is unknown, the kind is wrong, or the value
  is not finite, outside the range, or fractional for an integer. A value that would break an
  ordering rule is accepted and the dependent field follows the rule (see Decisions).
  `EXPORTED_RUNTIME_METHODS` gains `ccall` for the string arguments.
- Site: `web/src/renderer/params.ts` checks the schema and values JSON at runtime (version, kinds,
  ranges, finite numbers) and checks each value again before sending it; `ControlPanel.tsx` builds
  the panel from the schema: the toolbar's camera presets, mode, pause, respawn and view switches,
  then tabs and sections in the ImGui order, each number with a slider (logarithmic where ImGui's is)
  and an exact-value field, colors as linear RGB fields, a Reset per section. It re-reads the values
  4 times a second while the renderer runs, so keyboard and mouse changes in the scene show. The site
  starts the renderer with `--no-ui`; F1 still shows the ImGui panel.
- `tests/ParamSchemaTest.cpp` (ctest `param_schema`, no GPU): unique ids, lookups by id and address,
  every default inside its range, refused writes (NaN, ±infinity, out of range, fractions, negative
  colors, wrong kind, unknown id) leave the value alone, reset, and the JSON.

### Decisions
- A value that would break one of the six ordering rules (`fire.lifeMax`, `fire.upSpeedMax`,
  `fire.stop2`, `smoke.lifeMax`, `smoke.size1`, `flicker.gustIntervalMax`) is accepted and the
  dependent field follows the rule, as in the ImGui panel; read the values back to see the result.
  `resetSection` restores the section's parameters listed in the table; Params fields with no table
  row (camera presets, near/far, and so on) are not edited by either panel.
- One table instead of a separate JSON file: C++ is the source of truth, the JSON is generated from
  it at runtime, so the two panels cannot drift.
- Fixed while building the test: "Mesh edge fade start" had a slider range of 0.5–0.99, but its default
  is 0.38 and `water.frag` clamps it to 0.35–0.99. The range is now 0.35–0.99, the shader's clamp.
  This changes only the slider; the default and the render are unchanged.
- Groups with a heading are labelled groups (`role="group"`), because one section can hold two fields
  with the same label (Waves has "Fade start" for the spectrum and for the detail normals).
- The page panel leaves out the readouts (frame time, counts, the flicker plot) and the CPU-vs-GPU
  checks; they stay in the ImGui panel (F1).

### Verified
- Native: build, 13/13 ctests (including `ui_controls`, which clicks every ImGui control by label,
  and `param_schema`); renders md5-identical to master for the `lantern`, `reference`, `high` and
  flow-arrows/trails views at 640×360; with the UI on, only the frame-rate counter differs.
- Browser (Chrome in the Claude desktop browser pane, Apple M4, site served from a subpath):
  - Bridge calls from the test page: valid writes land in C++; NaN, out-of-range, fractional ints,
    negative colors, wrong kind, unknown ids and unknown actions are refused with their codes.
  - A scripted sweep of the whole panel: all 283 web controls reach C++ through their exact-value
    field (the 6 values tied by an ordering rule follow it), each out-of-range entry is refused with
    a message and changes nothing, 238 sliders change their value and stay in range, and every
    section's Reset restores its defaults.
  - Real mouse and keyboard: typing a value and pressing Tab commits it; dragging the Sun height
    slider moves the sun; arrow keys on a focused slider step it without changing pages; Space there
    does not pause the scene; the Wireframe and Reference buttons change the picture.
  - Layout at 1400 px (panel beside the scene) and 375 px (panel below, no horizontal overflow).

### Not checked
- Other browsers, a real phone or touch input, a screen reader, and the deployed site.
- The color fields were checked through the red component only (the bridge call is the same for all
  three).

## Web port — Step 4: the journey page (2026-12-06)

### What changed
- `web/src/content/journey.json` is the chapter list (13 chapters). `scripts/capture-journey.sh`
  reads it, builds each named commit from `git archive` outside the repo, and renders that commit's
  binary. `reference` is always rendered; `lantern` and `high` only when that binary's usage lists
  them. `--no-ui` is passed only when the usage lists it. Lantern count and seed stay at the
  commit's defaults.
- PNG originals stay in the work directory. The site copies are 36 WebP files and
  `web/public/journey/captures.json` (schema version 1). The Journey page loads the chapter list
  and that file, and a before/after slider clips the after image.
- `README.md` says how to run the capture and that it cannot run in CI.

### Decisions
- M0 (`6386584`) has an ImGui panel (`showUi_` starts true, F1 toggles it, and the screenshot is
  taken after `drawUi`) and its usage has no `--no-ui`. The claim that M0 has no UI to hide does
  not match that source. The capture records `no --no-ui in this commit's usage`, and the page says
  when the before and after flags differ. Later commits do pass `--no-ui`.
- The slider only pairs a view when both commits rendered it. M1–M3 compare `reference` only. M4's
  after commit has `high`, and M5's after commit has `lantern`, but the earlier side does not, so
  those views are captured and not offered as a pair.
- Chapter text is paraphrased from the listed NOTES headings or commit messages. The lantern-detail
  span (`d67ef71`..`44b4aed`) also contains commits that are not text sources, including dropping
  the paper glyphs. The chapter text does not describe that. The close-ups show glyphs on the
  before lantern and the cord and flowers on the after lantern.
- The chapter date is the after commit's author date. M4's NOTES heading says 2026-11-12; the
  commit `c54931a` is dated 2026-11-13, and that is the date on the page.
- `web/node_modules` was not present. `npm ci` installed the existing lockfile. `package.json` and
  the lockfile were not changed, and no package was added.

### Verified
- `bash -n scripts/capture-journey.sh` exited 0. `shellcheck` is not installed.
- Full capture, exit 0 (about 10 min): 15 commits built and 36 renders. Each WebP decoded and was
  1280×720. Each PNG was 2560×1440. `captures.json` lists 36 captures.
- Second run, exit 0 (about 5 min): all 15 builds printed `REUSE`, and no commit was built again.
  35 of 36 PNG md5s matched the first run. `6386584` `reference` did not
  (`36e2dbff52e1a88a631a75ea111a9957` then `3e8a3d8627101e8bb63223175c74bf05`). That frame includes
  the ImGui FPS readout and frame-time graph. The published file is the second run.
- No chapter's before and after were md5-identical on every shared view. `far-water-ring` matches
  on `high` and `lantern`, and differs on `reference`. `297e528` and `436c092` match on all three
  views; they are not a chapter pair (M9 is deliverables, and `436c092` is the before side of
  fire-polish).
- `npx tsc -b --noEmit` in `web/` exited 0 after `npm ci` (the `tsconfig.tsbuildinfo` it wrote was
  deleted). `npm run build` exited 0. `dist/journey` is 2.8M, 37 files. The page's parser accepts
  the chapter list (13) and `captures.json` (36).
- `git diff --stat HEAD -- src shaders CMakeLists.txt` is empty. The same diff against `master` is
  not: this branch's merge-base with master is `0da7622` (step 2), and master has since added the
  parameter-schema work. Those files were not edited here.
- Opened six WebPs: M0's grid and panel, M1's sunset and flat water, a fire-polish lantern close-up,
  the troughs-fix lantern close-up, the lantern-detail close-up, and the latest reference view.
  One WebP was probed again at 1280×720 and decoded with ffmpeg.

### Not checked
- No browser tool was available, so the page was not opened. Not checked: images loading in the
  page, the slider with a pointer or arrow keys, the Before/After buttons, arrow keys staying on
  the slider instead of changing pages, the console, or a 375 px layout. The site's arrow-key
  handler already returns when the event target is an input; that was read, not tried in a browser.
- Motion, other cameras, flow arrows, and a native rebuild or ctest of this tree. Only stills at
  frame 240. Only this Mac's GPU.

## Web port — Step 5: the references page (2026-12-06)

### What changed
- `web/src/pages/References.tsx` replaces the placeholder. It reads
  `web/src/content/references.json`, checks the shape at runtime, and shows an error on the page if
  that check fails.
- The page has two parts. Research is the six works in `docs/research/ocean_realism.md` §4, each
  with what the note took from it and with the URLs from that list. Techniques are cards grouped
  into water, lanterns, fire and smoke, and light and image. Each card names the repo files and,
  where the notes connect them, the research entries. Every entry shows the doc section its text
  came from.
- `web/src/pages/references.css` styles that page with the existing palette variables.
  `web/tsconfig.json` sets `resolveJsonModule` so the JSON import type-checks. `README.md` says
  what the page holds and where its text lives.

### Decisions
- Wording is paraphrased from `docs/research/ocean_realism.md`, `NOTES.md`, and `docs/report.md`.
  No citation was added beyond the six lines in the research note's sources. Schlick and the ACES
  fit stay as the project notes name them (M1, ocean-realism Step 1); they are not extra papers.
  The Fresnel card cites the report's rendering section, which describes the current shading and
  does not use the name Schlick.
- Darles is listed because §4 lists the survey. The note never names a technique taken from it, and
  the card says that. Gamper is linked from the JONSWAP card because the same source line tags the
  thesis with the JONSWAP spectrum. The note does not say the amplitudes were copied from the thesis.
- iWave stays unlinked. The ripple notes attribute it to Tessendorf's "Interactive Water Surfaces",
  and §4's Tessendorf line is "Simulating Ocean Water", a different title.
- None of the techniques the step asked for were dropped: the docs describe each of them. No card
  for the optional FFT ocean (NOTES: Step 5 not started) or for Johanson's projected grid. The
  horizon card is the far-water ring the renderer draws; the Johanson entry says the plan kept that
  pass instead of the grid.
- Related-research links go to `?research=` on the references route. A `#id` link would replace the
  hash that `HashRouter` uses as the path. Paper and file links open in a new tab with
  `rel="noreferrer"`. File and research lists are labelled on the `<ul>`, not given their own
  headings, so the outline stays the paper and technique names.
- Text is blue on cream, or cream on the blue section headings. Mist is only a border.

### Verified
- `npx tsc -b --noEmit` in `web/`: exit 0, no diagnostics. It wrote `web/tsconfig.tsbuildinfo`;
  that file was deleted. `npm run build` in `web/`: exit 0 (`tsc --noEmit -p .`, then Vite 8.4.1,
  31 modules, built in 196 ms). This worktree had no `web/node_modules`. Nothing was installed or
  upgraded: the commands used a copy-on-write clone of an existing `node_modules` for the same
  `package-lock.json`, and that clone was removed afterwards.
- Source check (python3): PASS. All six titles and every URL appear verbatim in
  `docs/research/ocean_realism.md`. Every `files` path exists. Every number in each `usedFor` and
  `summary` (and in technique names) appears in that entry's source file. Each recorded heading
  also occurs in its source file.
- `git diff --stat master -- src shaders CMakeLists.txt` is empty.

### Not checked
- Layout in a browser, horizontal overflow at 375 px, console errors, and that the links open the
  right GitHub and paper URLs. This session had no browser tool, and nothing was installed to add
  one. The renderer was not run; this step does not change it.

## Web port — Step 6: polish (2026-12-06)

### What changed
- Hiding the browser tab pauses the renderer's loop. Showing the tab resumes it only while the
  live page is the one on screen. The listener is one `visibilitychange` handler on the stage, added
  and removed in an effect. It calls the existing `pauseRenderer` / `resumeRenderer`. Leaving the
  live page still pauses, as before.
- When the live render cannot run (`unsupported`, `error`, `stopped`, or `context-lost`), the status
  box also shows `journey/228c95a-reference.webp` (desktop build, reference camera, frame 240,
  2026-12-02) and a link to the journey. The existing message, the Reload button, and the log stay.
  The loading line is unchanged.
- At viewports up to 800 px, buttons and links in the header, the settings panel, the status box,
  the journey page, and the references page are at least 44 px tall. The canvas box clips a canvas
  the renderer left at an older size, so that size cannot widen the page. Above 800 px the control
  sizes are the ones already there.
- `web/tsconfig.json` had `resolveJsonModule` twice, both `true`. Vite 8's parser rejects the
  duplicate, so the second line was removed. The setting is still on.

### Decisions
- The loading text stays "Downloading the renderer…". The Emscripten glue already replaces it:
  `Downloading data...`, then `Downloading data... (loaded/total)` while `lanterns.data` arrives,
  then `Running...` just before the runtime starts. An empty status string is ignored. Nothing was
  added for progress.
- No precompressed copies and no service worker. This note does not say what GitHub Pages compresses.
- Sliders and number fields were not enlarged. At 375 px they sit in the full-width panel (a range
  about 247 px wide, a number field 88 px wide) and nothing overflows. The 44 px rule was applied to
  buttons and links.
- Release flags were not changed. See Measured.
- `web/node_modules` was not present. Nothing was installed or upgraded. The commands used a
  copy-on-write clone of an existing `node_modules` for the same `package-lock.json`.

### Measured
Sizes are `wc -c` and `gzip -9c file | wc -c` on `web/dist` after `npm run sync-renderer` (from the
existing `build-web` in the rendering-demo worktree, not a new renderer build) and `npm run build`.
The journey gzip figure is the sum of gzip -9 of each of the 37 files, not one archive. WebP barely
shrinks.

| File | Bytes | gzip -9 |
|---|---:|---:|
| `renderer/lanterns.js` | 152164 | 40058 |
| `renderer/lanterns.wasm` | 1004463 | 417166 |
| `renderer/lanterns.data` | 254626 | 117023 |
| `assets/index-J_jO3Lo0.js` | 321154 | 101077 |
| `assets/index-BSNfxZBC.css` | 10221 | 2693 |
| `journey/` (37 files, sum) | 2266311 | 2246753 |
| `index.html` | 495 | 342 |

`CMakeLists.txt` does not pass `-O2`, `-O3`, `-Os`, or `-g`. If `CMAKE_BUILD_TYPE` is unset it
defaults to `Release` (lines 13–15). The README and `.github/workflows/pages.yml` configure with
`-DCMAKE_BUILD_TYPE=Release`. The `build-web` these files came from has
`CMAKE_CXX_FLAGS_RELEASE=-O3 -DNDEBUG` and `CMAKE_EXE_LINKER_FLAGS_RELEASE` empty. Its ninja link
rule still runs `em++` with those compile flags (`-O3 -DNDEBUG`) plus the `target_link_options` in
`CMakeLists.txt`. Those link options have no `-g` and no source map. Debug info (`-g`) is on the
Debug and RelWithDebInfo flag strings, not on Release. I would leave this. `-Os` is what CMake
records for MinSizeRel and might make a smaller wasm, but that is a different build, it can change
how fast the scene runs, and it was not measured here.

### Verified
- `npx tsc -b --noEmit` in `web/`: exit 0. It wrote `web/tsconfig.tsbuildinfo`; that file was deleted.
  The same command was run again after the last edit: exit 0, and the buildinfo was deleted again.
- `npm run build` in `web/`: exit 0 (`tsc --noEmit -p .`, then Vite 8.4.1). The first run failed
  before the duplicate `resolveJsonModule` line was removed (Vite's JSON parser). The run after that
  removal, and the run after the last CSS edit, both exited 0.
- `git diff --stat master -- src shaders CMakeLists.txt` is empty.
  `git diff --stat web/step4-journey -- src shaders CMakeLists.txt` is empty.
- Headless Chrome (the installed Google Chrome, no extra packages) against `python3 -m http.server`
  on 127.0.0.1:8771 serving `web/dist`. The server was stopped afterwards.
  - `#/`, `#/journey`, and `#/references` at 375×812 and at 1440×900:
    `documentElement.scrollWidth` equals `clientWidth` (overflow 0). At 375 every `a` and `button`
    measured at least 44 px. At 1440 the header links are 32 px and the panel buttons 29 px, the
    sizes from before the narrow-screen rule.
  - With `getContext` forced to return null, the live page says WebGL 2 is unavailable, shows the
    228c95a still (display 299×168, natural 1280×720), and does not start the module. Overflow 0.
  - Losing the WebGL context on a page that started at 375 shows the context-lost message, the
    Reload button, and the same still. Overflow 0. Losing it at 1440 and then resizing the viewport
    to 375 also leaves overflow 0; the canvas box is 375 px wide.
  - Clicking "See how the scene was built" goes to `#/journey` and the Journey heading.
  - On the live page, setting `visibilityState` to `hidden` and dispatching `visibilitychange` called
    `_lanterns_pause` once. Setting it back to `visible` called `_lanterns_resume` once. The same
    hidden-then-visible cycle after moving to `#/journey` called neither. A fresh document opened on
    `#/journey` had no `Module` before or after that cycle.
- `web/public/renderer/` is gitignored (`web/.gitignore`). `git status` does not list those files.
  They were not deleted.

### Not checked
- The operating system hiding the tab. Chrome rejected `Page.setWebLifecycleState`
  (`Unidentified lifecycle state`). The pause check used a scripted `visibilityState` and a
  `visibilitychange` event.
- Strict Mode's effect replay. The production bundle does not replay effects. The listener is
  removed in the effect cleanup; that path was not watched on the dev server.
- The `error` and `stopped` screens in the browser. They use the same still as the two states that
  were opened.
- A physical phone, iOS focus zoom, and any browser other than this headless Chrome.
- Whether the live frame matches the desktop still. Headless Chrome did run the wasm renderer.
  That was not a pixel comparison.
- What GitHub Pages serves compressed, and a deployed URL.

## Web port — ripple readback warning (2026-12-06)

Chrome logged, on every refill of a ripple readback buffer: `performance warning: READ-usage buffer was written, then fenced, but written again before being read back. This discarded the shadow copy that was created to accelerate readback.`

### Cause
Chrome's `fenceSync` is not a GL sync. `WebGLFenceSync::insertQuery` begins and ends a `GL_READBACK_SHADOW_COPIES_UPDATED_CHROMIUM` query. `GLES2Implementation::AllocateShadowCopiesForReadback` then allocates a shadow copy for every `GL_STREAM_READ` buffer written since the previous fence. If that shadow is still allocated, it logs this warning and discards the copy. The shadow is released by a fast-path `getBufferSubData` (`UnmapReadbackShm`) or by `glBufferData` (`GetOrCreateBuffer` frees it). It is not released by deleting the sync object.

The live frame calls `collectReadback` once, then `RippleSim::update` once. `update` calls `startReadback` once even when that frame takes 0 fixed steps. `startReadback` will not write a slot whose fence is still set. `readFull` unbinds `GL_PIXEL_PACK_BUFFER` before its `glReadPixels` and is not on this path (shift check and the exit summary only).

A page that repeats only this ring (three `GL_STREAM_READ` pack buffers, one `readPixels` plus `fenceSync` per frame, and on a later frame `clientWaitSync` with timeout 0, `deleteSync`, `getBufferSubData`) was run in Chrome 158.0.8127.108, window visible:

- 90 frames, 3 slots: 89 warnings. 88 reads succeeded; the first sample was the framebuffer clear, 0.25.
- 1 slot: a warning on every recycle (44 warnings, 44 reads, 45 timeouts). `clientWaitSync` returned `GL_CONDITION_SATISFIED` on success and never `GL_ALREADY_SIGNALED`, because the sync is deleted on the turn it first signals.
- Reading before `deleteSync`, calling `getBufferSubData` twice, and waiting one extra frame so the status is `GL_ALREADY_SIGNALED` all still warned.
- `bufferData` of the same size and `GL_STREAM_READ` immediately before `readPixels`: 0 warnings, and the sample was still 0.25.

So the copy does happen, and the shadow from the previous fence is still allocated when the buffer is filled and fenced again.

### Fix
`gfx::reallocatePackBuffer`, called from `startReadback` after the pack buffer is bound and before `glReadPixels`. The web build re-specifies the buffer, which frees the shadow. Desktop returns without a GL call, so the native readback calls are unchanged. The bytes `collectReadback` copies are still the `glReadPixels` that follows, on the same frame as before.

### Verified
- Native `cmake --build build` (Release): exit 0. The log printed no compiler warnings.
- `ctest --test-dir build --output-on-failure`: exit 0, 13/13 passed, 152.57 s. `ui_controls` was 142.42 s; `ripple_check` passed.
- Native screenshots, `--window 640x360 --no-ui --frames 120` (framebuffer 1280×720 on this 2× display), before any edit and after the fix. All five pairs are the same md5: lantern `e299c702efcda252e42bbc86dfe8efba`, reference `59998fb95a9d6883b6d824b3526ec277`, high `56300561bb33bece965fd95326d2458d`, `--camera reference --flow-arrows --trails` `b452a2fbe60aece1fae43f90c7c94421`, splat `c68c4da95b56c52a5b826fa2d7f92c1e`. `--splat` drops one mouse-sized ripple ahead of the camera; that pair matches too. The `[Ripples]` line's readback max `|h|` matched on each pair (lantern 0.0086 m, reference 0.0091 m, high 0.0084 m, flow 0.0091 m, splat 0.0091 m).
- The app's summary does not print `readbacks` or `readbackSkips`. A temporary printf, removed afterward, on `--camera lantern` with the same 120 frames: before 119 readbacks, 0 skipped; after 119 and 0. The lantern png from those two runs had the same md5 as the lantern pair above.
- Web `emcmake cmake -S . -B build-web -DCMAKE_BUILD_TYPE=Release` and `cmake --build build-web`: exit 0. CMake warned three times that cmake 4.2.3 does not support Emscripten shared libraries. `em++` warned `unexpected binaryen version: 134 (expected 133)`. No other warnings. `build-web/` is gitignored (`git check-ignore` matches `.gitignore:2:build-web/`). It is not in `git status`.
- `bash web/scripts/sync-renderer.sh build-web`: exit 0. `web/node_modules` was already present (typescript and vite); nothing was copied or installed. `npx tsc -b --noEmit` in `web/`: exit 0; `tsconfig.tsbuildinfo` was deleted. `npm run build`: exit 0 (Vite 8.4.1).
- Chrome 158, visible window, `http://127.0.0.1:8827/lantern-floating-hawaii/#/` (and a second load on port 8829). Canvas 1856×1426, `visibilityState` visible. For 30 s after the canvas had a size: no console warnings and no errors. The readback warning did not appear. One network 404 was logged during the initial load, before that window, on both loads; the message did not name the URL. The page does not link a favicon, and the server 404s `/favicon.ico`. Ripple counters are not on `window` (`Module` is an object; the other matching names are browser globals).
- The standalone page above, with `bufferData` before each `readPixels`, is the same operation as `reallocatePackBuffer`.

### Not checked
- A ripple ring from a left click on the live page. Clicks were sent on the water (about 45% across the canvas and 62% down). Over the next fraction of a second the picture changes in the same places it changes with no click (waves and lanterns). A ring was not separated from that.
- Any browser other than this Chrome, and whether `getBufferSubData` now takes Chrome's shadow fast path or still stalls. The warning is gone; that path was not timed.
- Native motion beyond these still frames. The five screenshot pairs are one frame each.

## Web port — nav spacing, reference bullets, coarse-pointer tap targets (2026-12-06)

### What changed
- Branch `web/nav-spacing` from master. CSS only under `web/src/`; no renderer or dependency changes.
- Narrow/coarse tap-target rules in `web/src/styles.css`, `web/src/pages/journey.css`, and
  `web/src/pages/references.css` now use `@media (max-width: 800px), (pointer: coarse)`. The 800 px
  layout breakpoint (live grid, panel border, page-hint) stays `@media (max-width: 800px)` only.
- Nav links that become `inline-flex` get `column-gap: 0.25em` so the page number and title keep a
  space when the whitespace text node is dropped.
- Reference list links use `display: block` (selector `.references li > a`) so the list marker lines
  up with the first line when a URL wraps; paragraph links are not selected.

### Verified
- `npx tsc -b --noEmit` in `web/`: exit 0; `tsconfig.tsbuildinfo` deleted. `npm run build`: exit 0
  (Vite 8.4.1). `web/node_modules` was already present; nothing installed. `web/public/renderer/`
  already had the wasm files; `sync-renderer` was not run.
- Local `web/dist` served as `http://127.0.0.1:8841/lantern-floating-hawaii/` via
  `python3 -m http.server` (stopped afterwards). Compared to
  `https://chaolin99.github.io/lantern-floating-hawaii/` in Chrome 158 (visible window, CDP).
- `matchMedia('(pointer: coarse)')`: true under mobile+touch emulation at 375×812, 812×375, and
  1024×768; false at 1440×900 without touch. Touch emulation alone flipped coarse; 
  `Emulation.setEmulatedMedia` with `pointer: coarse` also returned true when tried.
- Glyph gap (page-number right edge to first title glyph): before at 375×812 was 0 px; after was
  4 px (`column-gap: 4px`). At 1440×900 without touch, before and after both 4.1875 px.
- Visible `a`/`button` under 44 px tall: after was 0 at 375×812, 812×375, and 1024×768 (with
  coarse). Before was 0 at 375×812 only; 29 / 64 / 76 under-44 targets on live / journey /
  references at 812×375 and at 1024×768. At 1440×900, before and after matched (29 / 64 / 76).
- Layout at width 800 vs 801 (local, touch): 800 stacks the live panel (`border-top` 4 px, hint
  `none`); 801 keeps side-by-side (`border-left` 4 px, hint `block`) while nav stays 44 px via
  coarse. Overflow was 0 on every checked route/viewport. Console error/exception count was 0.
- References list markers at 375×812 with coarse pointer, measured from screenshot pixels against
  `Range` line boxes on the first wrapped link: paper links and related research sat beside the last
  line before (`inline-block`) and beside the first line after (`block`). The first Files link does
  not wrap at that width. At 1440×900 without touch the three list crops are byte-identical before
  and after.
- `git diff --stat master -- src shaders CMakeLists.txt` empty.
- Journey (diagnose only, deployed, 375×812): after scrolling to the bottom and waiting, 18 of 26
  `.compare img` nodes had `complete && naturalWidth > 0`. Incomplete ones were `loading="lazy"`,
  still visible (`display:block`, non-zero size); none were `display:none`. Unselected camera views
  are not in the DOM. Black frames match the unloaded `.compare-frame` background
  (`--palette-blue-deep`).

### Not checked
- A physical phone or any browser other than this Chrome.
- Whether every Journey WebP eventually finishes on a slow link; only one scroll-and-wait sample.
- Pixel identity of the live wasm canvas before vs after (CSS-only change).

## Web port — scene pixel budget (2026-12-06)

### What changed
- Web-only offscreen HDR scene cap at `kWebScenePixelBudget` = 1920×1080 (2,073,600 px) in
  `src/render/RenderContext.h`. When the canvas drawing buffer is larger, both dimensions scale by
  `sqrt(budget/(w·h))` (rounded, aspect kept, ≥1×1). Desktop (`!gfx::kWebGL`) never caps: render size
  equals the output framebuffer.
- `RenderContext` keeps `fbWidth`/`fbHeight` as the scene size (HDR, bloom, reflection base, particle
  / water texel uniforms) and adds `outWidth`/`outHeight` for the final composite viewport. `hdr_`
  color filtering was already `GL_LINEAR`; no filter change.
- Pointer picks stay on window/CSS coordinates with the output aspect for the projection. Screenshot
  readback still reads the default (output) framebuffer. FrameStats / Perf / DebugUI report scene
  size when it differs from the canvas.

### Measured (native M4, orbit, median of 3; from prior timing)
| window | FB | MP | GPU total ms | ~FPS |
|---|---|---:|---:|---:|
| 640×360 | 1280×720 | 0.92 | 8.2 | 75 |
| 960×540 | 1920×1080 | 2.07 | 14.2 | 58 |
| 1088×900 | 2176×1800 | 3.92 | 20.7 | 42 |

### Verified
- Native `cmake --build build`: exit 0, no compiler warning lines. `ctest --test-dir build
  --output-on-failure`: exit 0, 13/13. Five screenshot pairs
  (`--window 640x360 --frames 120 --no-ui` lantern/reference/high/flow+trails, and
  `--window 1088x900 --camera orbit`) match md5 before vs after:
  lantern `e299c702…`, reference `59998fb9…`, high `56300561…`, flow `b452a2fb…`,
  orbit-1088 `c4bd5913…`.
- Web: `emcmake cmake -S . -B build-web -DCMAKE_BUILD_TYPE=Release` exit 0 (CMake 4.2.3 Emscripten
  shared-library warning ×2). `cmake --build build-web` exit 0 (`em++` binaryen 134 vs expected 133
  warning). `sync-renderer.sh`, `npx tsc -b --noEmit`, `npm run build` all exit 0.
- Chrome 158 visible window, CDP. BEFORE =
  `https://chaolin99.github.io/lantern-floating-hawaii/`, AFTER = local `web/dist` under
  `/lantern-floating-hawaii/` on 127.0.0.1. GPU: ANGLE Metal Apple M4. Console errors / shader
  compile-link messages: 0 on timing, look, input, and resize. Scene sizes on AFTER from the budget
  formula (no live C++ scene log in `--no-ui` page mode): phone 1125×1704 uncapped; tablet
  1491×1390; iPad Pro 1010×2053; 1440 CSS-canvas 1583×1310; 1920 CSS-canvas 1735×1195.
- 10 s rAF, two runs each, alternating before/after (mean fps): phone ~55–60 both sides; tablet
  ~38–44 both (small over-budget); iPad Pro before ~29 / after ~43–46; 1440 before ~27–28 / after
  ~42–43; 1920 before ~16 / after ~36–39.
- Look (Paused, confirmed `aria-pressed=true`): phone before/after look like the same sharpness at
  uncapped size. At 1440 the after frame is the scene at 1583×1310 upscaled to 2176×1800; the full
  frame shows lanterns, reflections and glow intact. The 2× "lantern" crops landed on dark water, so
  close-up softness of a lantern was not compared.
- Input on AFTER @ 1440: right-drag while paused changed the framebuffer md5 (orbit). Left click on
  water while unpaused changed the image; a ring was not cleanly separated from ongoing wave motion
  in the crop.
- Resize AFTER 1440→375→1920: sizes as above, still animating (t0/t1 md5 differ), no console errors.

### Not checked
- Any browser other than Chrome 158 on this M4, or a physical phone/tablet.
- GPU timer breakdown in the browser (web timers not relied on here).
- Pixel-perfect still-frame match of the web canvas to native.
- Whether left-click ripple rings are always visible against wave motion without pausing/other cues.
