# Real-Time Floating Lantern Simulation

**CS 655 final project report** · C++17 / OpenGL 4.1 core · Apple Silicon

| Final reference shot | Reference photograph |
|---|---|
| ![M9 reference shot](screenshots/m9.png) | ![Lanterns floating in Hawaii](../assets/reference/Lantern-floating-Hawaii.jpg) |

Demo video: [`docs/demo.mp4`](demo.mp4) (75 s, 1280×720, H.264). Build and controls: [`README.md`](../README.md). Decisions and per-milestone notes: [`NOTES.md`](../NOTES.md).

---

## 1. Overview and change of theme

The original proposal described an indoor fireplace with particle fire and smoke. The course topics stay the same—**particle systems and fire/smoke, in C++/OpenGL**—but the scene is a sunset ocean with hundreds of floating paper lanterns, matching the reference photograph.

That change adds ocean and flow work that was not in the fireplace pitch: Gerstner waves with a shared CPU/GPU model, a divergence-free curl-noise current, buoyancy and soft collisions for the lanterns, and a GPU ripple height field. Lighting and post-processing (planar reflections, many flickering point lights, HDR bloom, ACES) carry the look of the photo: warm paper glow and long vertical streaks on the water.

The implementation follows nine milestones (M0–M9) in `IMPLEMENTATION_PLAN.md`, ending in this report and the demo video.

---

## 2. Particle system design

Particles are **CPU-simulated** in a fixed pool (`fx::ParticleSystem`, default capacity 20,000). A free-list stack plus a dense alive list means emit and kill allocate nothing per frame. Each particle stores position, velocity, age, life, sizes, seed, type (fire / smoke), and owner lantern.

Update order: semi-implicit Euler → forces → age → recycle when `age ≥ life`. Fire and smoke share the pool; typed updates age only one type so emitters cannot double-step each other.

Rendering uses **instanced camera-facing quads**. Per-instance data (world position, diameter, life fraction, fade) is streamed every frame with buffer orphaning (`GL_STREAM_DRAW`). The fragment shader builds a soft radial falloff analytically—no sprite texture. Soft-particle depth fade samples a blitted copy of the scene depth so sprites dissolve against paper and water instead of cutting hard edges.

**LOD** (`fx::LodManager`) sorts lanterns by camera distance each frame:

| Tier | Default count | Fire | Smoke | Light |
|---|---|---|---|---|
| Near | 40 | full rate | yes | nearest 16 are point lights |
| Mid | 80 | 15/s, larger sprites | no | emissive only |
| Far | rest | glow billboard | no | emissive only |

Per-lantern weights blend over 0.5 s when a lantern changes tier, so raising or lowering the counts in the UI does not pop.

---

## 3. Fire and smoke model

**Fire** lives in **lantern-local** space (units of lantern size), so the flame follows bob, tilt, and yaw. Emission is at the wick; spawn rate scales with flicker. Forces: world-up buoyancy mapped into lantern space (flame stays upright when the float tilts), curl-noise turbulence, and a spring toward the vertical axis for a teardrop shape. Particles above 80 % of the inner height age faster. A particle is culled as soon as its sprite bound leaves the inner box, so fire never draws outside the paper.

Color over life is four HDR stops (white-yellow → orange → dark red) evaluated on the GPU. Blending is additive (`GL_ONE, GL_ONE`), depth test on, depth write off. Paper is split around the fire: far panels write depth (for soft fade) before the fire; near panels alpha-blend after it so the flame shows through.

**Smoke** is emitted in **world space** from the top opening of near-tier lanterns, at `4/s × (1.3 − flicker)` (more when the flame dips). It rises with drag toward the flow-field wind, grows from 0.05 m to 0.4 m, and peaks at alpha 0.08. Drawn with normal alpha blending, sorted back to front, after the paper.

**Flicker** is one scalar per lantern in [0.6, 1.2]: two FBM layers plus rare Poisson gusts. The same value drives fire spawn rate, smoothed paper glow, point-light intensity, and (through the emissive paper) the water reflection streaks.

---

## 4. Ocean and flow simulation

**Gerstner waves** (`sim::WaveModel` ↔ `shaders/common/waves.glsl`) share one parameter block uploaded as a UBO. Default set: eight waves, wavelengths 0.6–12 m, amplitudes 0.01–0.12 m. The CPU height query searches the rest position for three iterations so buoyancy samples the same surface the mesh draws. A debug check over 100 points reports CPU↔GLSL agreement on the order of 1e-6 m and mesh error under 1 cm.

**Flow** (`sim::FlowField`): steady drift + Stokes drift from the wave set + curl of 3D simplex noise (divergence-free). The same noise runs on the CPU (lanterns) and in GLSL (flow-arrow debug view). Yaw rate relaxes toward local vorticity. Soft collisions use a 1 m spatial hash; overlapping pairs are separated with low restitution. Mean nearest-neighbour spacing stays within about ±20 % of its start over minutes.

**Ripples** (`sim::RippleSim`): a 512×512 RG32F ping-pong texture over a 64 m field, stepped with the 2D damped wave equation in a fragment shader (OpenGL 4.1 has no compute). Lantern vertical motion and mouse clicks splat Gaussians; edges absorb. The water shader adds ripple height and normals; lanterns read a one-frame-late 64×64 PBO copy for buoyancy. CFL is checked at startup and shown in the panel (default Courant ≈ 0.08).

---

## 5. Rendering

Main scene goes to an **RGBA16F** FBO with depth. Order (simplified): reflection pass → sky → shoreline → water → lantern solids → city lights → paper (far) → fire → far glow → paper (near) → smoke → bloom → ACES → sRGB.

**Planar reflection** is half-resolution with a clip plane, then a separable blur. The water samples it with a screen-space offset that stretches more vertically than horizontally, which turns each lantern into the photo’s long wobbly streak. The analytic sky reflection from the Gerstner normals fills uncovered water; the planar target carries lanterns, shoreline, and city lights.

**LightManager** picks the 16 nearest lit lanterns each frame into a UBO. Intensity follows smoothed flicker; a distance band fades lights in and out of the set. Water gets Blinn-Phong specular from those lights; lantern wood and paper get Lambert from neighbours.

**Paper** is cream-to-orange tinted, with transmitted candle glow brightest on the lower middle of each panel, a faint fibre pattern, and optional glyph bands. Bloom (5-level dual-filter style chain) and ACES tone mapping keep the HDR candle and sun from clipping to chalk.

---

## 6. Performance

Measured on an **Apple M4**, macOS, Release build, hidden window, vsync off, **1280×720** framebuffer (`--window 640x360`), reference camera, 10 s of sim time (`--frames 600`). Defaults: 200 lanterns, LOD 40/80, 16 lights, ripples and reflection on.

| Lanterns | Fire + smoke (alive) | Far glow | Avg frame | FPS | GPU scene | GPU ripples |
|---:|---:|---:|---:|---:|---:|---:|
| 50 | ~1,420 | 0 | 5.0 ms | ~201 | 1.84 ms | 0.59 ms |
| 100 | ~1,600 | 0 | 4.1 ms | ~246 | 1.84 ms | 0.61 ms |
| 200 (default) | ~1,670 | 80 | 4.4 ms | ~229 | 1.90 ms | 0.46 ms |
| 500 | ~1,700 | 380 | 5.4 ms | ~184 | 2.10 ms | 0.58 ms |

With LOD, fire/smoke counts stay near the near+mid budget even at 500 lanterns; cost shifts to instanced draws and collision. The §13 budget is 16.6 ms (60 FPS); defaults sit around **4–5 ms (~200+ FPS)** at the target resolution. Absolute GPU timers on this machine jump between a fast and a slow clock state between runs; every measured run stayed above 60 FPS at 1280×720.

CPU lantern + particle simulation for the default scene is roughly 0.3–0.4 ms per frame (two fixed steps), inside the 3 ms sim budget.

---

## 7. Comparison with the reference, limits, and future work

**Matches.** Low camera over dark water; orange horizon under a dusky cloud band; dark shoreline with city lights on the right; many warm cube lanterns denser toward the horizon; paper glowing from inside; long vertical reflection streaks; soft bloom on lanterns and sun.

**Limits.** The planar mirror is at y = 0, so a lantern on a crest can sit slightly above its streak. Streaks are weaker inside the sun glitter path. Fire is omitted from the reflection pass (paper glow carries it). Scrolling detail normals on the water were never added. Eddies are gentle weaves rather than closed loops at the default drift. Retina (2560×1440) timings vary with GPU clock state.

**Stretch / future work** (not required for this submission): hero canoe lantern, shared wind on flame and drift, embers, burn-out and re-release, FFT ocean mode, and interactive continuous PNG frame dump beyond the scripted `--demo` recorder used for the video.

---

## Deliverables checklist

| Item | Location |
|---|---|
| Source (CMake + FetchContent) | repository root |
| Demo video (60–90 s) | `docs/demo.mp4` |
| This report | `docs/report.md` |
| Screenshots | `docs/screenshots/m1.png` … `m9.png` |
| Build / run / controls | `README.md` |
