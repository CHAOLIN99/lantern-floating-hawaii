# Lantern Floating Hawaiʻi

**CS 655 final project report** · C++17 / OpenGL 4.1 core · Apple Silicon

| Final reference shot | Reference photograph |
|---|---|
| ![M9 reference shot](screenshots/m9.png) | ![Lanterns floating in Hawaii](../assets/reference/Lantern-floating-Hawaii.jpg) |

Demo video: [`demo.mp4` (v1.0 release)](https://github.com/CHAOLIN99/lantern-floating-hawaii/releases/download/v1.0/demo.mp4) (75 s, 1280×720, H.264). Build and controls: [`docs/development.md`](development.md); using the website: [`README.md`](../README.md). Decisions and per-milestone notes: [`docs/history/NOTES.md`](history/NOTES.md).

---

## 1. Overview and change of theme

The original proposal described an indoor fireplace with particle fire and smoke. The course topics stay the same—**particle systems and fire/smoke, in C++/OpenGL**—but the scene is a sunset ocean with hundreds of floating paper lanterns, matching the reference photograph.

That change adds ocean and flow work that was not in the fireplace pitch: Gerstner waves with a shared CPU/GPU model, a divergence-free curl-noise current, buoyancy and soft collisions for the lanterns, and a GPU ripple height field. Lighting and post-processing (planar reflections, many flickering point lights, HDR bloom, ACES) carry the look of the photo: warm paper glow and long vertical streaks on the water.

The implementation follows nine milestones (M0–M9) in [`docs/history/IMPLEMENTATION_PLAN.md`](history/IMPLEMENTATION_PLAN.md), ending in this report and the demo video.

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

**Fire** lives in **lantern-local** space (units of lantern size), so the flame follows bob, tilt, and yaw. Emission is at the wick above a short dark wax body; spawn rate scales with flicker (default 70/s near-tier). Forces: world-up buoyancy mapped into lantern space (flame stays upright when the float tilts), curl-noise turbulence, and a spring toward the vertical axis for a teardrop shape. Particles above ~70 % of the inner height age faster. Containment tests a small core around each particle (not the full stretched sprite), so large soft sprites are not culled at birth against the float; cull rates stay well under 1 %.

Sprites are **bottom-anchored** on the wick and grow upward (stretch ≈ 1.75×), so the teardrop sits above the wax instead of being depth-clipped by it. Near-tier flames are short (about a quarter of the inner height) and colored like a candle: a dim blue base at the wick, a bright yellow body, and an orange tip. Sprite intensity is kept low enough that overlapping sprites don't clip to flat white; a soft additive halo around each near/mid flame, pulsing with the flicker, adds the scattered glow. Soft-particle depth fade is off for fire by default (it was eating the base against the float/candle). Mid-tier keeps a reduced rate with larger sprites (bright points); far tier is still a single glow billboard.

Color over life is four HDR stops evaluated on the GPU. Blending is additive (`GL_ONE, GL_ONE`), depth test on, depth write off. Paper is split around the fire: far panels write depth before the fire; near panels alpha-blend after it. Near the wick the paper thins (alpha ≈ 0.42) so the flame shows through, and emissive is dimmed over the wax’s panel projection so the dark candle reads through. The near paper also glows around the flame's apparent position, from how close the view ray passes to the flame (`flameBloom` in `shaders/common/lantern.glsl`). (`docs/screenshots/fire_close.png` predates these flame changes.)

**Smoke** is emitted in **world space** from the top opening of near-tier lanterns, at `4/s × (1.3 − flicker)` (more when the flame dips). It rises with drag toward the flow-field wind, grows from 0.05 m to 0.4 m, and peaks at alpha 0.08. Drawn with normal alpha blending, sorted back to front, after the paper.

**Flicker** is one scalar per lantern in [0.6, 1.2]: two FBM layers plus rare Poisson gusts. The same value drives fire spawn rate, smoothed paper glow, point-light intensity, and (through the emissive paper) the water reflection streaks.

---

## 4. Ocean and flow simulation

**Gerstner waves** (`sim::WaveModel` ↔ `shaders/common/waves.glsl`) share one parameter block uploaded as a UBO (up to 32 waves). Default set: **28 waves**, wavelengths **0.6–14 m** (log-uniform, calm harbor), amplitudes from a **JONSWAP** spectrum (U10 wind speed), directions in **±85°** of the wind with a **cos²** lobe, steepness clamped so Σ Q k A ≤ 0.6 (defaults measure ≈ 0.18). The CPU height query searches the rest position for three iterations so buoyancy samples the same surface the mesh draws. A debug check over 100 points reports CPU↔GLSL agreement on the order of 1e-6 m and mesh error under 1 cm.

**Flow** (`sim::FlowField`): steady drift + Stokes drift from the wave set + curl of 3D simplex noise (divergence-free). The same noise runs on the CPU (lanterns) and in GLSL (flow-arrow debug view). Yaw rate relaxes toward local vorticity. Soft collisions use a 1 m spatial hash; overlapping pairs are separated with low restitution. Mean nearest-neighbour spacing stays within about ±20 % of its start over minutes.

**Ripples** (`sim::RippleSim`, ocean realism Step 6): a 512×512 RG32F ping-pong texture over a **32 m** field (6.25 cm texels), stepped with **Tessendorf iWave** in a fragment shader (OpenGL 4.1 has no compute): a 13×13 deep-water vertical-derivative kernel (optional capillary term) with velocity damping α. Mouse clicks and lantern bob apply **narrow velocity impulses**, not height jumps, so a click makes a spreading train of thin concentric rings. Edges absorb; the water shader adds ripple height/normals and folds lost ripple slope into σ²; lanterns read a one-frame-late 64×64 PBO copy for buoyancy. Soft stability (`ω_max·dt`) is shown in the panel.

---

## 5. Rendering

Main scene goes to an **RGBA16F** FBO with depth. Order (simplified): reflection pass → sky → shoreline → water mesh → far-water fill → lantern solids → city lights → paper (far) → fire → far glow → paper (near) → smoke → bloom → ACES → sRGB.

**Planar reflection** is half-resolution with a clip plane, then a short separable blur, then a mip chain. The water samples it with a modest screen-space normal offset plus a **dense, IGN-jittered anisotropic tap ladder** along screen Y whose half-length is hard-capped to roughly 1.5–3 lantern heights (so streaks stay under their lanterns instead of running to the frame bottom). Higher along-streak mips kill shore-light ghost rows.

**Rough water (ocean realism Step 1 + polish + fix3).** Per-pixel slope variance σ² comes mainly from unresolved Gerstner / detail / micro / ripple fade (tiny wind floor) so near water stays crisp instead of a viscous sheen. That σ² blurs the analytic sky reflection over a small per-pixel-rotated Vogel cone, drives a GGX sun glitter lobe (soft anisotropic path is far-only; near water uses GGX on ripple normals), and uses a water Fresnel with a strong flat-water bias so swell faces do not cut dark/orange puddle cells. Tunables live under Rendering → Water roughness.

**Wave spectrum + dispersive detail (ocean realism Step 2 + fix3).** The Gerstner set uses JONSWAP amplitudes, a wide cos² wind lobe, and slightly higher Q for pointed crests (auto-clamped so Σ Q k A ≤ 0.6). Small-scale detail is a **looping Tessendorf slope array** (128² × 48 layers, ω = √(g k) quantized to 2π/T) sampled at two rotated non-integer scales — the pattern evolves instead of rigidly scrolling. Look-only micro-ripples in the water fragment shader also use ω = √(g k). Controls live under Waves → JONSWAP / Detail normals. Motion frames: `--series <prefix> --series-times 0,0.1,0.2,0.5`.

**Horizon fill (ocean realism Step 3 + polish).** A far-water pass ray-intersects y = 0 beyond the mesh, drawn as a ring from just inside the mesh edge to the horizon (outer vertices at infinity, depth clamp on), so neither the sky nor the mesh interior pays for it; the mesh fades into that shade over a wide outer band. Shared shading blends geometric Fresnel toward flat-water Fresnel so swell faces do not cut a hard dark/orange seam. Narrow aerial fog with a lifted/dimmed fog color melts the sea into the sky without flooding mid-frame orange. Controls live under Rendering → Horizon fill.

**Water lighting polish (ocean realism Step 4).** Crest subsurface adds a warm/teal body glow on backlit steep faces (weighted by \(1 - F\)); deep color shifts slightly when looking down near the camera; specular AA folds screen-space normal variance into σ² and caps GGX / lantern Blinn-Phong peaks so single-pixel glitter does not flicker. Controls live under Rendering → Water lighting.

**Dispersive click ripples (ocean realism Step 6).** Replaces the non-dispersive 2D wave equation (same phase speed for every wavelength → one jelly-like ring) with iWave. Tunables: gravity, α, capillary length, mouse/lantern splat size and impulse depth, impulse step count; field placement still recenters with the camera. Controls live under Ripples.

**LightManager** picks the 16 nearest lit lanterns each frame into a UBO. Intensity follows smoothed flicker; a distance band fades lights in and out of the set. Water gets roughness-aware Blinn-Phong specular from those lights (sun on water is GGX); lantern wood and paper get Lambert from neighbours.

**Lanterns** are fully procedural, no textures. The paper wraps the outside of a hidden frame and has a folded double-layer edge, and fibre and pulp-thickness noise. Transmitted light shifts from hot and pale near the flame to deep amber farther out, and a little bounced candle light fills the inside. The float is a pale grained board with rounded corners and top edge, darker sides and a wet waterline, lit warm by the paper. A twisted twine cord with a knot is tied around the paper's base, with flower mounds at the two front corners. The mirrored reflection pass leaves the cord and flowers out, since it can't resolve them. Bloom (5-level dual-filter style chain) and ACES tone mapping keep the HDR candle and sun from clipping to chalk.

---

## 6. Performance

Measured on an **Apple M4**, macOS, Release build, hidden window, vsync off, **1280×720** framebuffer (`--window 640x360`), reference camera. Defaults: 200 lanterns, LOD 40/80, 16 lights, ripples and reflection on. After ocean realism Steps 1–4, Step 6 (iWave), fix2, and fix3 (dispersive detail):

| Lanterns | Fire + smoke (alive) | Far glow | Avg frame | FPS |
|---:|---:|---:|---:|---:|
| 200 (default, warm, `--screenshot … --frames 600`) | ~2,400 | 80 | 10.2 ms | **~98** |

With LOD, fire/smoke counts stay near the near+mid budget. The §13 budget is 16.6 ms (60 FPS); warm defaults sit around **~98 FPS** at the target resolution. Absolute GPU timers on this machine still jump between a fast and a slow clock state; warm measured runs stay above 60 FPS at 1280×720. `--wave-check` / `--ripple-check` PASS.

CPU lantern + particle simulation for the default scene is roughly 0.2–0.4 ms per frame (two fixed steps), inside the 3 ms sim budget. Containment culls are ~0–3 particles over a 10 s run at defaults (≪ 1 % of emitted).

---

## 7. Comparison with the reference, limits, and future work

**Matches.** Low camera over dark water; orange horizon under a dusky cloud band; dark shoreline with city lights on the right; many warm cube lanterns denser toward the horizon; paper glowing from inside; short vertical reflection streaks under lanterns; soft bloom on lanterns and sun; gently rippled near water.

**Limits.** The planar mirror is at y = 0, so a lantern on a crest can sit slightly above its streak. Streaks are weaker inside the sun glitter path and from the high view. A soft dark/warm falloff can still follow large swell faces beside the glitter path. Near-camera sun glitter is broken into glints more than in fix2 but can still read soft where sky halo remains. Fire is omitted from the reflection pass (paper glow carries it). Eddies are gentle weaves rather than closed loops at the default drift. Retina (2560×1440) timings vary with GPU clock state.

**Stretch / future work**: ocean realism Step 5 (optional full FFT displacement for medium scales), plus earlier stretch ideas (hero canoe, wind, embers, burn-out, continuous frame dump).

---

## Deliverables checklist

| Item | Location |
|---|---|
| Source (CMake + FetchContent) | repository root |
| Demo video (60–90 s) | [`demo.mp4`, v1.0 release](https://github.com/CHAOLIN99/lantern-floating-hawaii/releases/download/v1.0/demo.mp4) |
| This report | `docs/report.md` |
| Screenshots | `docs/screenshots/m1.png`, `m5.png` … `m9.png`, `fire_close.png`, `ocean_before.png`, `ocean_after.png`, `ocean_after_high.png` |
| Build / run / controls | `docs/development.md` |
