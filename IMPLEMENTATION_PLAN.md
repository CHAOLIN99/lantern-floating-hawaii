# Implementation Plan: Real-Time Floating Lantern Simulation

> **For the Cursor agent:** this is the working spec for the project. Build it **milestone by milestone**, in order. Do not start a milestone until the one before it meets its acceptance criteria. When a decision isn't covered here, pick the simplest option that fits the constraints in §3 and write it down in `NOTES.md`.

---

## 0. Background and what changed

The original proposal (`CS 655 Project Proposal Real-Time Fireplace Simulation.md`) described a fireplace with particle fire and smoke in C++/OpenGL. **The course topics and toolchain stay the same: particle systems and fire/smoke, in C++/OpenGL.** The scene is new:

| Original proposal | This plan |
|---|---|
| Indoor fireplace with logs | Sunset ocean with many floating paper lanterns (reference: `Lantern-floating-Hawaii.jpg`) |
| One big fire | A small candle flame **inside every lantern**, made with particles |
| Smoke from the fire | A thin wisp of smoke from the top of each lantern (near lanterns only) |
| Flickering point light in the fireplace | Each lantern flickers and lights the paper, the water, and its neighbors |
| (none) | **New: ocean and flow simulation.** Wave surface, surface currents that carry the lanterns, buoyancy, and ripples |

### Target look (from the reference photo)
- Low camera, a few meters above the water, looking toward a sunset horizon.
- Sky: orange and gold near the horizon, fading to dusky blue-grey, with a dark cloud band.
- A dark shoreline silhouette on the right with small warm city lights.
- Dark blue water with soft waves, broken into wavy reflections.
- 100 to 300 square paper lanterns (cube-like, warm cream/orange paper, thin dark wooden frame, a flat wooden float underneath). They get smaller and denser toward the horizon.
- Each lantern glows from inside. Its reflection is a **long, wobbly vertical streak** on the water. This is the key visual to get right.
- Optional "hero" lantern: a larger house-shaped lantern with a roof on a small canoe (stretch goal).

---

## 1. Scope

### In scope (required for the final submission)
1. **Ocean surface**: a sum of Gerstner waves, animated on the GPU, with matching height queries on the CPU.
2. **Flow simulation**:
   - a surface current field (steady drift plus divergence-free curl-noise swirl) that moves the lanterns;
   - buoyancy and tilt from the waves (spring-damper);
   - lanterns pushing each other apart (soft collision through a spatial hash grid);
   - an interactive **ripple height field** (2D damped wave equation) that the lanterns disturb and that adds to the ocean surface.
3. **Particle system** (from the original proposal): spawn, move, age, recycle. Instanced, camera-facing, soft sprites.
4. **Candle fire inside each lantern**: particles rise, flicker, and change color from yellow to orange to red. They stay inside the lantern.
5. **Smoke**: a thin wisp that rises, grows, and fades, drawn with normal alpha blending (near lanterns only).
6. **Flicker-driven lighting**: one flicker value per lantern drives particle spawn rate, paper glow, and point-light strength.
7. **Water reflection** of the lanterns and sky (planar reflection, distorted by the wave normals, with Fresnel).
8. **HDR, bloom, and tone mapping**, so the lanterns glow like in the photo.
9. **Procedural sunset sky and distant shoreline** with city lights.
10. **Dear ImGui panel** with live controls (§9).
11. **Real-time speed**: at least 60 FPS at 1280×720 on an Apple Silicon Mac (M1 or newer) with default settings.
12. **Deliverables**: source code, a short demo video, and a brief report with screenshots (§12).

### Stretch goals (only after everything in scope is done)
- A hero house-shaped lantern on a canoe, like in the photo.
- Embers or sparks leaving lantern tops now and then.
- Wind that bends flames and smoke **and** pushes the lanterns (one wind vector used by both).
- FFT ocean (Tessendorf) as a second wave mode that you can switch to.
- Lanterns slowly burning out and new ones being released near the camera.
- A frame-capture mode that dumps PNG frames for a smooth video.

### Out of scope (do not build)
- Full 3D Navier–Stokes / volumetric fluid for the water or fire.
- Loading external 3D models. All geometry is procedural.
- Shadows from lantern lights.
- Underwater rendering, foam, or spray.
- Windows/Linux build fixes beyond keeping the CMake portable.

---

## 2. Tech stack

| Item | Choice |
|---|---|
| Language | C++17 |
| Graphics API | **OpenGL 4.1 Core Profile** (see §3) |
| Window/input | GLFW 3.4 |
| GL loader | GLAD (generated for GL 4.1 core) |
| Math | GLM |
| UI | Dear ImGui (GLFW + OpenGL3 backends, `#version 410`) |
| Image writing (screenshots, optional frame capture) | stb_image_write |
| Build | CMake ≥ 3.20, dependencies through `FetchContent` |

No other libraries without a note in `NOTES.md` explaining why.

---

## 3. Hard constraints (read before writing any code)

1. **macOS supports only OpenGL 4.1.** That means **no compute shaders, no SSBOs, no `glDebugMessageCallback`, no image load/store**. All GPU simulation must use **fragment shaders writing into textures (ping-pong FBOs)**. CPU simulation is fine where noted.
2. Create the context with:
   ```cpp
   glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
   glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
   glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
   glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
   ```
3. Handle **Retina**: use `glfwGetFramebufferSize` for viewports and FBO sizes, not the window size.
4. All shaders start with `#version 410 core`.
5. Use a **fixed simulation timestep** (`dt = 1/120 s`, accumulator pattern, at most 8 substeps per frame). Rendering interpolates or uses the latest state.
6. The **same wave function** must be used on the CPU (for lantern buoyancy) and in GLSL (for the water mesh). Keep the wave parameters in one struct and upload it as a uniform block. Add a debug check that compares the two (§11).
7. Units: meters and seconds. +Y is up. The water rest plane is at y = 0.
8. No exceptions in the hot path. Check GL errors with a `GL_CHECK()` macro in Debug builds only.

---

## 4. Project layout

```
Final project/
├── CMakeLists.txt
├── IMPLEMENTATION_PLAN.md        (this file)
├── NOTES.md                      (agent's running decision log)
├── README.md                     (build/run/controls)
├── assets/
│   └── reference/Lantern-floating-Hawaii.jpg
├── external/                     (filled by FetchContent; GLAD sources checked in here)
├── shaders/
│   ├── common/        noise.glsl, waves.glsl, lighting.glsl, tonemap.glsl
│   ├── sky.vert/.frag
│   ├── shoreline.vert/.frag
│   ├── water.vert/.frag
│   ├── ripple_step.frag          (wave equation step, ping-pong)
│   ├── ripple_splat.frag         (add disturbances)
│   ├── lantern.vert/.frag        (frame, float, paper; instanced)
│   ├── particle.vert/.frag       (fire and smoke; instanced billboards)
│   ├── fullscreen.vert
│   ├── bright_pass.frag, blur.frag, composite.frag
│   └── debug_lines.vert/.frag
├── src/
│   ├── main.cpp
│   ├── App.h/.cpp                (window, main loop, fixed timestep)
│   ├── gfx/
│   │   ├── Shader.h/.cpp         (load, #include support for common/*.glsl, hot reload)
│   │   ├── Mesh.h/.cpp           (VAO/VBO/EBO, instancing helpers)
│   │   ├── Framebuffer.h/.cpp    (HDR FBO, ping-pong pair)
│   │   ├── Texture.h/.cpp
│   │   └── Camera.h/.cpp         (orbit + fly modes)
│   ├── sim/
│   │   ├── WaveModel.h/.cpp      (Gerstner params, CPU height/normal queries)
│   │   ├── FlowField.h/.cpp      (current + curl noise)
│   │   ├── RippleSim.h/.cpp      (GPU wave-equation height field)
│   │   ├── LanternSim.h/.cpp     (buoyancy, drift, collision, recycling)
│   │   ├── SpatialHash.h/.cpp
│   │   └── Flicker.h/.cpp
│   ├── fx/
│   │   ├── ParticleSystem.h/.cpp (pool, emit, update, instanced draw)
│   │   ├── FireEmitter.h/.cpp
│   │   └── SmokeEmitter.h/.cpp
│   ├── render/
│   │   ├── SkyRenderer, ShorelineRenderer, WaterRenderer,
│   │   ├── LanternRenderer, ParticleRenderer, PostProcess,
│   │   ├── LightManager          (picks nearest N lanterns as point lights)
│   │   └── Renderer.h/.cpp       (pass order, §8)
│   └── ui/
│       └── DebugUI.h/.cpp        (ImGui panel)
└── docs/
    ├── report.md
    └── screenshots/
```

Shader files are loaded from disk at runtime (path set by CMake as `SHADER_DIR`). Pressing **F5** reloads all shaders.

---

## 5. Simulation spec

### 5.1 Ocean waves (`WaveModel`)

Use a sum of **N = 8 Gerstner waves** (allow up to 16 through a uniform block).

For wave *i* with direction **D**ᵢ (unit 2D vector), wavelength λᵢ, amplitude Aᵢ, steepness Qᵢ, and phase φᵢ:

- kᵢ = 2π / λᵢ, ωᵢ = √(g·kᵢ) (deep-water dispersion, g = 9.81)
- θᵢ = kᵢ (**D**ᵢ · **x₀**) − ωᵢ t + φᵢ
- Displaced position of a rest point **x₀** = (x, z):
  - P.xz = **x₀** + Σ Qᵢ Aᵢ **D**ᵢ cos θᵢ
  - P.y = Σ Aᵢ sin θᵢ
- Clamp Σ Qᵢ kᵢ Aᵢ ≤ 0.9 so the surface doesn't loop over itself.
- Compute the analytic normal (standard Gerstner normal formula). Don't use finite differences in the shader.

**Default wave set ("calm harbor at dusk")**: wavelengths from 0.6 m to 12 m, amplitudes 0.01 to 0.12 m, directions spread ±35° around a main wind direction, random phases from a fixed seed. Overall the sea should look gently rolling, like in the photo.

**CPU height query.** Because Gerstner waves move points sideways, finding the height at world position **p** takes a small search. Start with **x₀ = p**, then repeat 3 times: **x₀** ← **x₀** − (P.xz(**x₀**) − **p**). Then return P.y(**x₀**) and the normal. Function: `WaveSample WaveModel::sample(glm::vec2 worldXZ, float t) const;`

**Water mesh**: a camera-centered grid. Use a 256×256 high-detail patch near the camera, plus a large low-detail ring or a projected-grid skirt out to the horizon (about 2 km). Snap the grid to the cell size so it doesn't swim. Fade the wave amplitude to 0 with distance to avoid aliasing.

### 5.2 Surface current / flow field (`FlowField`)

The horizontal current at world position **x** and time t is:

```
u(x, t) = U_drift + s · curl(ψ(x · f, t · τ)) + u_stokes(x, t)
```

- `U_drift`: a steady drift away from the camera toward the horizon. Default 0.15 m/s, adjustable in the UI.
- ψ: a scalar 3D simplex noise (x, z, slowly changing time). The 2D curl (∂ψ/∂z, −∂ψ/∂x) is **divergence-free**, so lanterns swirl around but don't bunch up or spread out unnaturally. Defaults: f = 0.05 /m, s = 0.25 m/s, τ = 0.05.
- `u_stokes`: a small Stokes drift along the main wave direction, Σ ωᵢ kᵢ Aᵢ² **D**ᵢ, times a UI multiplier (default 1).
- Use the same noise function on the CPU and in GLSL (for the debug view only).

**Debug view**: draw an arrow grid of `u` on the water (line shader), switched on in the UI.

### 5.3 Ripple height field (`RippleSim`)

This is the "flow simulation" you can see and touch. It is a GPU 2D damped wave equation on a **512×512 RG32F ping-pong texture** (R = current height, G = previous height) covering a **64 m × 64 m** square that follows the camera (re-center by whole cells when the camera moves more than 8 m, and shift the texture contents).

Step (in `ripple_step.frag`, run at the fixed timestep):
```
h_new = (2h − h_prev + c²·dt²/dx² · (h_N + h_S + h_E + h_W − 4h)) · damping
```
- Defaults: c = 1.2 m/s, damping = 0.995. The CFL condition c·dt/dx ≤ 0.5 must hold. Check it at startup and lower c if it fails.
- **Splats** (`ripple_splat.frag`): each lantern near the camera (inside the field) adds a small Gaussian bump whose size depends on its vertical speed. The rings should spread out when a lantern bobs. A mouse click on the water (ray against the y = 0 plane) adds a bigger splat.
- Edges: absorbing (fade the height to 0 over the outer 16 texels).
- The water shader samples the ripple texture for **extra height** (vertex) and **normal perturbation** (fragment, central differences), with a smooth fade at the field's edge.
- Lanterns also **feel** the ripples: read back a downsampled copy (64×64) of the ripple texture once a frame with `glReadPixels` into a PBO, one frame late, so the GPU doesn't stall. Add it to the wave height for buoyancy. If this costs too much, turn it off with a UI toggle and write that down.

### 5.4 Lantern dynamics (`LanternSim`)

Data per lantern (struct of arrays or a plain `std::vector<Lantern>`):
```
pos (vec3), velXZ (vec2), velY (float), orientation (quat), angVel (vec3),
yaw (float), size (float: 0.25–0.45 m edge), baseHeight, seed (uint),
flicker (Flicker state), alive, age
```

Each fixed step:
1. **Buoyancy (vertical)**: target y = (average wave+ripple height at the 4 corners of the float) + float draft offset. Critically damped-ish spring: `velY += (k·(target − y) − c·velY)·dt`. Defaults: k = 40, c = 2·√k·0.7.
2. **Tilt**: fit a plane through the 4 corner heights to get the surface normal **n**. Turn the lantern's up axis toward **n** with a spring-damper on angular velocity. Limit the tilt to 20°. Lanterns with a bigger float tilt less (scale by 1/size).
3. **Drift (horizontal)**: `velXZ += (u(pos) − velXZ) · drag · dt`, with drag = 1.5 /s. Add a little per-lantern random wander from its seed.
4. **Yaw**: a slow spin driven by the local curl of the flow (vorticity · 0.5) plus damping.
5. **Collision**: put lanterns in a uniform `SpatialHash` grid (cell = 1 m). For each pair closer than rᵢ + rⱼ (r = 0.6·size·√2), push them apart by half the overlap each and cancel the approaching part of their velocity (restitution 0.1).
6. **Recycling** (reuses the particle idea at a larger scale): when a lantern goes past the far edge of the play area (default: a 120 m × 400 m strip ahead of the camera) or its age passes its lifespan, respawn it near the camera side with a random position and size. Fade it in over 1 s with an emissive ramp so nothing pops.

Spawn distribution: denser and smaller with distance, as in the photo (sample the depth with a bias toward far, and scale the size down a bit with distance). Default count is 200, adjustable from 20 to 500 in the UI.

### 5.5 Flicker (`Flicker`)

One scalar per lantern, f(t) in [0.6, 1.2]:
```
f = 0.9 + 0.12·fbm1D(t·3.1 + seed) + 0.06·fbm1D(t·11.7 + seed·1.7) + gust
```
`gust` is a rare dip (Poisson events, about one every 8 to 20 s per lantern, lasting 0.3 s, down to −0.3), as if a breath of wind hit the candle.

f drives **all** of these together:
- fire particle spawn rate and starting size (×f),
- paper glow strength (×f, smoothed over about 50 ms),
- point-light strength if this lantern is one of the active lights (×f),
- water reflection brightness (through the emissive color in the reflection pass).

---

## 6. Particle system spec (`ParticleSystem`, `FireEmitter`, `SmokeEmitter`)

This is the core of the original proposal and must be clearly visible and adjustable.

### 6.1 Generic system
- **CPU-simulated**, fixed-size pool (default capacity 20,000), with a free list. No allocations per frame.
- Particle data: `pos (vec3), vel (vec3), age, life, size0, size1, seed, type (fire/smoke/ember), ownerLantern (int)`.
- Update order: integrate (semi-implicit Euler), apply forces, age, kill when age ≥ life, send dead ones back to the free list.
- Rendering: **instanced camera-facing quads**. One VBO with per-instance data (pos, size, color/alpha, rotation, type), streamed every frame with `glBufferData(..., GL_STREAM_DRAW)` orphaning or `glMapBufferRange` with `INVALIDATE_BUFFER`.
- Soft sprites: a procedural radial falloff in the fragment shader (no texture needed), plus **soft-particle depth fade** against the scene depth texture so sprites don't show hard edges where they cross the paper or water.

### 6.2 Candle fire (inside each lantern)
- The emitter is at the candle wick, at **lantern-local** (0, 0.15·size, 0) on the float. Particles live in **lantern-local space** and are turned into world space with the lantern's current transform at draw time. Then they follow the lantern as it bobs and don't leak through the paper.
- Spawn rate: 60 particles/s × f (near LOD; see 6.4). Life: 0.35 to 0.6 s.
- Starting velocity: up at 0.25 to 0.4 m/s (scaled by lantern size), with a small random sideways velocity.
- Forces: buoyancy acceleration upward (≈ 1.5 m/s²), sideways **curl-noise turbulence** (amplitude in the UI), and a pull toward the center axis (keeps a teardrop flame shape).
- Size: starts small, grows by about 1.6× by mid-life, then shrinks to 0. The flame should read as a **teardrop about 0.25·size tall**.
- **Color over life** (HDR, before tone mapping):
  - 0.00 → bright white-yellow (4.0, 3.4, 1.6)
  - 0.30 → yellow-orange (3.0, 1.6, 0.4)
  - 0.65 → orange-red (1.6, 0.45, 0.08)
  - 1.00 → dark red, alpha 0
- Blending: **additive** (`GL_ONE, GL_ONE`), depth test on, depth write off.
- **Containment**: kill a particle if it leaves the lantern's inner box. Particles above 80% of the inner height fade out faster.

### 6.3 Smoke wisp
- Emitted from the top opening of the lantern. Spawn rate 4 /s × (1.3 − f) (more smoke when the flame dips).
- Life 2 to 4 s. Rises at 0.15 m/s and slows down (drag). Pushed by the flow field's wind part and by curl noise.
- Size grows from 0.05 m to 0.4 m. Alpha peaks at 0.08 and fades out. Color is a warm grey lit from below by the lantern (0.25, 0.22, 0.2).
- Blending: **normal alpha** (`GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA`), drawn **after** the additive fire, sorted back to front (sorting smoke alone is fine; count stays small).
- Lives in **world space** (unlike fire), so it trails behind drifting lanterns.

### 6.4 Level of detail (needed to hit the frame-rate target)
Sort lanterns by distance to the camera every frame (partial sort is fine):
| Tier | Count (default) | Fire | Smoke | Light |
|---|---|---|---|---|
| Near | nearest 40 | full particle flame | yes | nearest 16 are real point lights |
| Mid | next 80 | 15 particles/s, bigger sprites | no | emissive only |
| Far | the rest | no particles: one glowing billboard (flicker-scaled) inside the paper | no | emissive only |

Tier sizes can be changed in the UI. Changing tiers must not cause a visible pop: blend between tiers over 0.5 s.

---

## 7. Rendering spec

### 7.1 Lantern geometry (procedural, `LanternRenderer`)
Build a unit-size mesh once and draw every lantern with **instancing** (per-instance model matrix, glow strength, color tint, size).
- **Float/base**: a flat wooden box, 1.3× the lantern width, 0.06 tall, dark brown, Phong.
- **Frame**: 12 thin edges (box beams 0.03 wide) around a cube with height 1.15× its width. Dark wood.
- **Paper panels**: 4 side quads (top open, bottom closed by the base), slightly inside the frame.
- Paper shading (the most important material):
  - Diffuse lighting from the sky and neighbor lights, plus **transmitted glow** from the candle: `emissive = paperColor · glow · f · (falloff from candle height)`, brightest in the lower middle of the panel (matches the photo's bright lower halves).
  - A faint fibre/texture pattern from procedural noise.
  - Random paper tint per lantern between warm cream (1.0, 0.85, 0.6) and soft orange (1.0, 0.6, 0.3).
  - Drawn **after** the fire particles, alpha-blended (alpha about 0.85), so the flame shows softly through the paper. Sort lanterns back to front for this pass.
- Optional: a small dark text/symbol band on some panels (procedural rectangles) for variety.

### 7.2 Water (`WaterRenderer`)
- Vertex: Gerstner displacement + ripple height (inside the ripple field).
- Fragment:
  - Normal = Gerstner normal + ripple normal + two scrolling detail normal maps made from noise (no textures from outside).
  - **Fresnel** (Schlick, F0 = 0.02) blends refraction color (deep blue-black, (0.01, 0.03, 0.06)) and reflection.
  - **Reflection** comes from a **planar reflection texture** (§7.3), sampled at screen coordinates offset by `normal.xz · distortionStrength`. Use **more distortion vertically** (scale the vertical offset 2–3× the horizontal) to get the **long vertical streaks** of light seen in the photo.
  - Sun specular: a sharp highlight plus a wide glow toward the sun direction.
  - Point-light specular from the 16 active lantern lights (Blinn-Phong, high shininess) to add sparkle near lanterns.
  - Fog/atmospheric perspective toward the horizon color.

### 7.3 Planar reflection pass
- Before the main pass, render the scene mirrored about y = 0 into a **half-resolution HDR FBO** with a clip plane (`gl_ClipDistance[0]`) that removes everything under the water.
- What goes in: sky, shoreline and its city lights, lantern frames and paper (emissive), and far-tier glow billboards. **Leave out** fire and smoke particles here (too costly for little visible gain); the paper glow carries the reflection.
- Blur it slightly (one separable blur pass) before sampling.

### 7.4 Sky and shoreline
- `sky.frag` on a fullscreen triangle at depth = 1: a vertical gradient (horizon orange (1.6, 0.7, 0.25) → mid peach → top dusky blue-grey (0.12, 0.14, 0.2)), a sun disc and halo just above the horizon, and an FBM cloud band with dark undersides lit at the edges by the sun. The sun direction can be changed in the UI.
- Shoreline: a low-poly silhouette ridge mesh made procedurally (1D noise for the height) about 1.5 km away on the right side. Very dark blue-black. Add about 150 tiny emissive point sprites for city lights, flickering a little, at the shoreline's base.

### 7.5 Lighting
- Directional "sun" light (low, warm, weak) + hemisphere ambient (sky color above, water color below).
- `LightManager` picks the **16 nearest lit lanterns** each frame and uploads them in a uniform block (`vec4 posRadius[16]; vec4 colorIntensity[16];`). The light position is the lantern's candle position in world space, and the color is warm (1.0, 0.6, 0.25). Intensity is scaled by f. Use a smooth range falloff (radius about 4 m) so lights switching in and out of the set can't be noticed.
- The water, lantern frames/floats, and the outside of nearby paper use these lights.

### 7.6 Post-processing (`PostProcess`)
- Main scene renders into an **RGBA16F** FBO with a depth texture (the depth is also used for soft particles).
- **Bloom**: bright pass (soft threshold around 1.0), a 5-level downsample/upsample chain (dual-filter or 13-tap downsample + tent upsample), added back with strength in the UI (default 0.6).
- **Tone mapping**: ACES (fitted) with an exposure setting. Then gamma / sRGB output.
- Optional subtle vignette.

---

## 8. Frame order (`Renderer::render`)

```
 1. Fixed-step simulation (accumulator):
      Flicker → FlowField(t) → LanternSim → Particle emit/update
 2. RippleSim: splat lantern & mouse disturbances, run step(s) (GPU ping-pong)
 3. LightManager: choose 16 nearest lights, upload UBO
 4. Reflection pass (mirrored camera, clip plane, half-res HDR FBO): sky, shoreline, lanterns
 5. Main HDR pass:
      a. sky
      b. shoreline + city lights
      c. water (samples reflection + ripple textures)
      d. lantern floats + frames (opaque)
      e. fire particles (additive, depth write off)       ← near/mid tiers
      f. far-tier glow billboards (additive)
      g. paper panels (alpha blend, back-to-front)
      h. smoke (alpha blend, back-to-front)
      i. debug lines (flow arrows, collision circles) if enabled
 6. Bloom → tone mapping → default framebuffer
 7. ImGui
```

---

## 9. ImGui control panel

Grouped into collapsible sections. Every value has a sensible default and a "Reset" button per section.

- **Performance**: FPS, frame time graph, sim step time, particle count alive/capacity, lantern counts per LOD tier, number of draw calls.
- **Scene**: lantern count (20–500), random seed + "Respawn all", time scale (0–3, plus pause), sun height/angle.
- **Waves**: global amplitude scale, global wavelength scale, wind direction, steepness Q, wave count, "Randomize".
- **Flow**: drift speed, drift direction, curl strength, curl frequency, Stokes multiplier, show flow arrows.
- **Ripples**: enabled, wave speed c, damping, lantern splat strength, mouse splat size, show ripple texture.
- **Lantern physics**: buoyancy k, damping ratio, tilt limit, drag, collision on/off, show collision circles.
- **Fire**: flame size, spawn rate, particle life, turbulence, upward buoyancy, the 4 color stops (color edit widgets), particle cap.
- **Smoke**: on/off, spawn rate, max alpha, growth.
- **Flicker**: amplitude, speed, gust frequency, gust depth.
- **LOD**: near tier count, mid tier count, active light count (0–16).
- **Rendering**: exposure, bloom strength/threshold, reflection distortion (horizontal/vertical), Fresnel F0, fog density, wireframe water.
- **Camera**: preset "Reference shot" (matches the photo framing), orbit/fly toggle, field of view.

---

## 10. Controls

| Input | Action |
|---|---|
| Right mouse drag | Orbit / look around |
| WASD + Q/E | Fly camera (fly mode) |
| Scroll | Zoom / change speed |
| Left click on water | Drop a ripple splat |
| Space | Pause / resume simulation |
| 1 | Jump to the "Reference shot" camera |
| F1 | Show/hide ImGui |
| F5 | Reload shaders |
| F12 | Save a screenshot to `docs/screenshots/` |
| Esc | Quit |

Input over ImGui windows must not move the camera (check `io.WantCaptureMouse`).

---

## 11. Milestones and acceptance criteria

Build and run after every milestone. Each one ends with a working program. Commit to git (or at least make a dated copy) at the end of each milestone.

### M0 — Project skeleton
- CMake + FetchContent for GLFW, GLM, ImGui; GLAD (GL 4.1 core) checked into `external/glad`.
- A window opens on macOS with a 4.1 core context. ImGui shows FPS. Retina-correct viewport.
- `Shader` class with `#include` support and F5 hot reload. Fixed-timestep loop. Camera (orbit + fly).
- **Accept when:** `cmake -B build && cmake --build build && ./build/lanterns` shows a cleared window with the ImGui panel at 60+ FPS, and resizing works.

### M1 — Sky, shoreline, flat water, HDR pipeline
- Sunset sky, shoreline silhouette with city lights, a flat water plane reflecting the sky color.
- HDR FBO → ACES → screen. Bloom working on the sun and city lights.
- **Accept when:** the "Reference shot" view has the same overall color layout as the photo (orange horizon, dark water, dark shore on the right). Save `docs/screenshots/m1.png`.

### M2 — Gerstner ocean
- `WaveModel` on CPU + `waves.glsl` on GPU sharing parameters through a UBO. Camera-centered grid with distance fade.
- Analytic normals, Fresnel, sun specular.
- **Debug check**: an ImGui button samples 100 random points with `WaveModel::sample` and draws small markers there. The markers must sit on the rendered surface (max error < 1 cm, shown in the panel).
- **Accept when:** gently rolling waves, no visible grid swimming, the error check passes, 60+ FPS.

### M3 — Lanterns float (no fire yet)
- Procedural instanced lantern mesh with paper material and a constant glow.
- `LanternSim`: buoyancy, tilt, drift with a constant current, spatial-hash collisions, recycling.
- **Accept when:** 200 lanterns bob and tilt believably with the waves, drift slowly toward the horizon, never overlap, and recycle without popping.

### M4 — Flow field
- Curl-noise current + Stokes drift + flow arrow debug view. Yaw spin from vorticity.
- **Accept when:** lanterns swirl in gentle eddies while drifting overall, with no clumping (lantern spacing stays about even over 2 minutes; show the average nearest-neighbor distance in the panel and check it stays within ±20% of its starting value).

### M5 — Particle system + candle fire
- Generic `ParticleSystem` (pool, instanced draw, soft sprites, soft-particle depth fade).
- `FireEmitter` in lantern-local space with color over life, turbulence, and containment.
- `Flicker` driving spawn rate and paper glow. Paper drawn after the fire.
- **Accept when:** each nearby lantern shows a small teardrop flame that flickers, glows through the paper, follows the lantern as it moves, and never shows outside the paper walls. Shows ≥ 5,000 live particles at 60+ FPS.

### M6 — Reflections and lantern lighting
- Planar reflection pass with clip plane; distorted, vertically stretched reflection in the water.
- `LightManager` with the 16 nearest flickering point lights affecting water and lanterns.
- **Accept when:** every lantern has a wobbly vertical light streak under it on the water, like in the photo. Light streaks flicker together with their lantern. Save `docs/screenshots/m6.png` next to the reference photo.

### M7 — Ripple simulation
- GPU wave-equation ripple field, lantern splats, mouse splats, absorbing edges, re-centering with the camera.
- Water shader uses ripple height + normals. Lanterns read ripple heights (PBO readback).
- **Accept when:** clicking the water makes rings that spread out, bounce lanterns, and fade. Bobbing lanterns leave faint rings. The CFL check is shown in the panel. No seams appear when the field re-centers.

### M8 — Smoke, LOD, polish
- Smoke wisps (world space, sorted). LOD tiers with smooth blending. Far-tier glow billboards.
- Finish the ImGui panel (§9) and controls (§10). README with build steps.
- **Accept when:** default settings run at **≥ 60 FPS at 1280×720 on Apple Silicon** with 200 lanterns. The performance panel shows numbers that back this up.

### M9 — Deliverables
- Record a 60–90 s demo video: the reference shot, a slow fly-over, ripple clicks, UI parameter changes (flame size, flow strength, wave height), and a flow-arrow debug view.
- Write `docs/report.md` (§12) with screenshots.

### Stretch (only after M9)
Hero canoe lantern → wind coupling → embers → burn-out and re-release → FFT ocean → PNG frame capture.

---

## 12. Report outline (`docs/report.md`, about 3–5 pages)
1. Overview and change of theme from the proposal (fireplace → floating lanterns), and why the course topics are still covered.
2. Particle system design (pool, emit/update/recycle, instancing, blending, soft particles, LOD).
3. Fire and smoke model (forces, color over life, flicker coupling, containment in lantern space).
4. Ocean and flow simulation (Gerstner model and CPU/GPU match, curl-noise current, buoyancy/tilt spring-damper, collision, ripple wave equation and CFL).
5. Rendering (HDR, planar reflections with vertical stretch, lantern paper material, many-lights selection, bloom/tone mapping).
6. Performance numbers (table: lantern count vs. particle count vs. FPS vs. frame time).
7. Side-by-side with the reference photo; limits and future work.

---

## 13. Performance budget (1280×720, Apple Silicon M1, default settings)

| Part | Budget |
|---|---|
| CPU simulation (lanterns + particles) | ≤ 3 ms |
| Ripple sim (GPU) | ≤ 0.5 ms |
| Reflection pass | ≤ 2 ms |
| Main pass | ≤ 7 ms |
| Post-processing | ≤ 1.5 ms |
| **Frame total** | **≤ 16.6 ms** |

If over budget, cut in this order: reflection resolution → mid-tier particle rate → near-tier count → water grid resolution → ripple texture size. Write down any cuts in `NOTES.md`.

---

## 14. Code rules for the agent

- Keep classes small and in the folders listed in §4. No god-objects besides `App`/`Renderer`.
- All tweakable values are in one `Params` struct (nested per section), passed by reference to systems and edited by `DebugUI`. No magic numbers in shaders: send them as uniforms or `#define`s from `common/*.glsl`.
- Keep the CPU wave/noise code and the GLSL wave/noise code next to each other in meaning, with a comment at the top of each pointing to the other file.
- Don't use `TODO` placeholders or stubbed functions to mark a milestone done. If something is cut, say so in `NOTES.md`.
- Update `README.md` (build, run, controls) and `NOTES.md` (decisions, deviations, measured FPS) at the end of every milestone.
- Before saying a milestone is done: do a clean build with no warnings at `-Wall -Wextra` (third-party code excluded), run the program, and check each acceptance item.
