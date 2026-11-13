# Research: Making the Ocean Look Natural

Two problems were reported in the current build:

1. **"Lines" on the water**: thin bright orange contour-like bands all over the sea, especially around the lanterns.
2. **A visible edge at the far end of the ocean**: the sea looks like it stops before the horizon.

This note explains the cause of each in the current code, summarizes the standard techniques from the literature, and ends with a concrete, ordered spec that the Cursor agent can implement.

---

## 1. Why the water looks fake now

### 1.1 The "lines"

Code: `shaders/water.frag`, `shaders/common/waves.glsl`, `src/Params.h` (`Params::Waves`).

| Cause | Where | Effect |
|---|---|---|
| **The water is a perfect mirror.** The reflection uses one reflected ray per pixel (`reflect(-v, n)` → `skyColor(r)`), with no roughness. | `water.frag` | The sky has a very bright, thin orange band at the horizon next to a dark sky above and dark water below. A perfect mirror shows either "bright band" or "dark" with almost nothing in between, so every slope change on the waves turns into a **hard-edged bright line**. Real water is never a perfect mirror at a distance, because tiny waves blur the reflection. |
| **Waves smaller than a pixel are simply dropped.** `gerstnerNormal(vRest, fwidth, …)` removes waves below pixel size. | `water.frag`, `waves.glsl` | When those waves are removed, their slope roughness is lost, so the distant sea becomes *smoother*, not rougher. That makes the mirror and line problem worse with distance. This is exactly the issue Bruneton et al. (2010) solve: lost slope detail should become **BRDF roughness**, not vanish. |
| **Only 8 Gerstner waves**, wavelengths 0.6–12 m, all within ±35° of one wind direction. | `Params::Waves` | Few waves with similar directions make long, regular, repeating crests. The pattern reads as man-made "stripes" rather than a random sea. Real seas have hundreds of components over a wide band of directions and scales. |
| **No small-scale detail normals.** Plan §7.2 asked for scrolling detail normals; M2 notes say these were skipped. | `water.frag` | Nothing breaks up the large smooth wave faces, so their reflections stay as clean bands. |
| **Reflections are sharp at all distances.** The planar reflection is sampled with one offset and blurred by a single fixed amount. | `water.frag` | Far reflections stay as crisp as near ones, which adds to the "drawn lines" look. |

### 1.2 The edge at the end of the ocean

| Cause | Where | Effect |
|---|---|---|
| **The water mesh is a finite square** (`waterHalfSize`, ring grid in `WaterRenderer::buildGrid`). Beyond it is only sky. | `WaterRenderer.cpp` | The camera is only a few meters up, so the true horizon is infinitely far, but the mesh ends at a finite distance. Between the mesh edge and the sky's horizon there is a strip where you see the sky shader instead of water, and that strip is a visible line. |
| **Fog is very weak** (`fogDensity = 0.00025 /m`, about 40% at 2 km). | `Params::Rendering` | The water at the mesh edge still has its own color and contrast, so its border with the sky doesn't blend away. |
| **The far water has a different color from the sky's horizon.** The far water is a mirror of a narrow sky band, while the sky right above the horizon is another color. | `water.frag`, `sky.glsl` | Even with no gap, there is a color jump right at the horizon line. In reality, far-away rough water reflects an *average* of the sky, which matches the sky's horizon color almost exactly. |

---

## 2. What the literature does

### 2.1 Geometry → normals → BRDF (Bruneton, Neyret & Holzschuch 2010)
The key paper for both problems. Each screen pixel represents the ocean as an **average height**, **average normal**, and a **roughness (slope variance)**. As distance grows, wave detail moves from geometry into normals, and from normals into roughness, so nothing is lost and nothing aliases. The far ocean becomes a rough surface whose reflection is a blurred sky. This removes the bright line bands and makes the far sea blend smoothly into the horizon.
- Practical version: for every wave that is filtered out at this pixel, add its slope variance (≈ ½·(k·A)² per wave) to the roughness σ². Use σ² in the sun highlight (Beckmann/GGX) and to blur the sky reflection.

### 2.2 Wave spectrum / FFT ocean (Tessendorf 2001/2004)
Realistic seas come from a **statistical spectrum** (Phillips, Pierson–Moskowitz, or **JONSWAP**) with random amplitudes and phases for *thousands* of waves. These are summed each frame with an inverse FFT on a 128²–512² tile. The result is a random, non-repeating, natural surface instead of a few regular waves. To hide the tile repeat, use 2–3 tiles ("cascades") of different sizes.
- On OpenGL 4.1 (no compute shaders), the FFT can be run as **fragment-shader ping-pong passes** (Stockham / butterfly passes, log₂N passes per direction).

### 2.3 Gerstner waves done better (Finch, *GPU Gems* ch. 1)
If staying with Gerstner waves: use many more waves (32–64) across a wide band of wavelengths and directions (±90° spread), give amplitudes from a spectrum instead of a straight line, keep steepness modest, and add **detail normal layers** for the small scales.

### 2.4 Infinite water to the horizon (Johanson 2004, projected grid)
The projected grid places mesh vertices evenly **in screen space** and projects them onto the water plane, so the water always reaches the horizon with no edge and with detail where the camera looks. A simpler option that works with the existing mesh: draw a **far-water pass** that ray-intersects the y = 0 plane per pixel all the way to the horizon, using the same shading (normals only, no displacement), and blend it with the near mesh.

---

## 3. Recommended plan (ordered, for the Cursor agent)

Do the steps in this order. Steps 1–4 fix both reported problems and are required. Step 5 is a larger upgrade to do only if the sea still looks too regular after 1–4.

Keep the existing CPU↔GPU wave match (`--wave-check`) working: **lantern buoyancy keeps using the Gerstner waves**. Anything added for looks only (detail normals, FFT normals, roughness) is not used by the CPU and doesn't need a CPU copy.

### Step 1 — Rough water reflections (fixes the lines)
- Compute a per-pixel **slope variance σ²**:
  - `σ²_base` (small constant from wind, tunable, e.g. 0.004),
  - **plus** the slope variance of every Gerstner wave filtered out by `gerstnerNormal` at this pixel (≈ ½·(kᵢ·Aᵢ)² × filtered fraction),
  - **plus** the variance of the detail normals that are faded out with distance (Step 2),
  - **plus** a distance term so very far water always ends up rough.
- Use σ² to:
  - **blur the sky reflection**: average the sky over a cone around the reflected ray (e.g. 8–16 jittered rays with a fixed blue-noise/Vogel pattern, or analytic: blend between `skyColor(r)` and a pre-blurred horizon gradient by σ);
  - **widen the sun highlight**: replace Blinn-Phong with a Beckmann/GGX lobe using σ², so the sun makes a soft glitter path, not a sharp line;
  - **blur the planar reflection** (lanterns, shoreline): sample the reflection texture with an offset/mip level that grows with σ and with distance. Generate mipmaps on the reflection texture so this is cheap.
- Use a roughness-aware Fresnel (Schlick with the average over the lobe), so grazing far water doesn't turn into a hard white band.
- **Accept when**: in the reference shot, the thin orange contour lines are gone; reflections are soft and continuous; the sun leaves a wide glittering path; lantern reflections stay as vertical streaks, softer the farther they are.

### Step 2 — More, more random waves + detail normals (fixes the regular stripes)
- Increase the Gerstner set to **24–32 waves** (UBO limit permitting; raise the plan's 16 cap). Spread directions over **±80–90°** around the wind, weighted toward the wind (cos² spread). Pick wavelengths log-uniformly from **0.3 m to 30 m** and set amplitudes from a **JONSWAP or Phillips spectrum** (instead of the current straight-line amplitude ramp). Lower steepness so Σ Qᵢ kᵢ Aᵢ ≤ ~0.6.
- Add **two or three detail normal layers** generated procedurally (no texture files): a tileable FFT- or noise-based normal map baked once at startup into a 256² texture (RG16F), sampled at 2–3 different scales and scroll directions/speeds, faded out with distance (with their variance moved into σ², Step 1).
- Keep the CPU wave model in sync with the new set (the CPU still only needs the large waves for buoyancy, but `--wave-check` must still pass for the geometry waves).
- **Accept when**: no repeated parallel crests are visible from the reference camera or from a high view; the surface looks random at all scales; `--wave-check` passes.

### Step 3 — Ocean reaches the horizon (fixes the edge)
Choose one:
- **(a) Far-water pass (recommended, least risk)**: after the mesh, draw a fullscreen pass with depth test that, for each pixel whose view ray goes below the horizon and wasn't covered by the mesh, intersects y = 0, and shades it with the same water function (normals + roughness only, no displacement). Make the mesh's outer rings fade into this pass over the last 20% of its radius.
- **(b) Extend the mesh to infinity**: add a final ring whose vertices are at infinity (homogeneous w = 0), so the mesh always reaches the horizon.
- **(c) Projected grid** (Johanson): replace the ring grid with a screen-space grid. Highest quality, most work.
Also:
- Make the sky below the horizon (`skyColor` for ray.y < 0) use the **same far-water color** function, so if any gap shows it already matches.
- Add **aerial perspective**: increase fog toward the horizon (height-based fog or a horizon blend over the last few degrees of view angle) and use the sky's horizon color as the fog color, so the sea melts into the sky like in the reference photo.
- **Accept when**: from the reference camera and while flying around, no line, gap, or color step is visible where sea meets sky; the horizon looks like a soft glowing line as in `Lantern-floating-Hawaii.jpg`.

### Step 4 — Lighting details that sell "real water"
- **Subsurface color on wave crests**: add a little warm/teal light to the side of waves facing away from the camera toward the sun (crests are thin and let light through). Small effect, big realism.
- **Deep color varies with view angle**: slightly lighter and greener when looking down steeply near the camera, darker toward the horizon.
- **Specular anti-aliasing**: clamp the sun and point-light highlights with σ² (from Step 1) so no single-pixel sparkle flickers between frames.
- **Accept when**: near waves show a subtle glow in their crests against the sunset; no flickering sparkle pixels in motion.

### Step 5 (optional) — FFT ocean for the small and medium scales
Only if Steps 1–4 still look too regular:
- Implement a Tessendorf FFT with a **JONSWAP** spectrum on the GPU using fragment-shader butterfly passes (GL 4.1): one 256² tile for 1–10 m waves, one 64–128² tile for 0.1–1 m, sampled with different scales so the repeat doesn't show.
- Use the FFT output for **normals and small displacement only**. Large waves stay Gerstner so lantern buoyancy and `--wave-check` don't change.
- This is the plan's existing stretch goal "FFT ocean"; add a UI toggle between Gerstner-only and Gerstner + FFT.

### Step 6 — Clicked ripples look like water, not jelly
**Why it looks like jelly now** (`shaders/ripple_step.frag`, `Params::Ripples`):
- The ripple field solves the plain wave equation, where **every wavelength travels at the same speed** (c = 1.2 m/s). Real water is **dispersive**: in deep water long waves run faster than short ones (phase speed √(g/k)), and very short capillary waves run faster again. That is why a stone dropped in water makes a **train of many thin rings** that spreads out and gets wider over time. With no dispersion, a click makes one smooth ring that keeps its shape, which looks like a wobbling gel.
- The mouse splat is a **wide, deep, smooth bump** (Gaussian σ = 0.6 m, 10 cm deep), so it only holds long wavelengths: one big soft swell instead of sharp small ripples.
- The splat is added as **height**, so the whole patch jumps instantly. Real impacts push the water's **vertical velocity** and the dip forms over a few frames.

**Fix — iWave (Tessendorf, "Interactive Water Surfaces", 2004)**:
- Replace the Laplacian update with the iWave update: `h_new = h·(2 − α·dt) − h_prev·(1 − α·dt)·… − g·dt²·(G ∗ h)`, where G is the precomputed **vertical-derivative kernel** of the deep-water dispersion relation ω² = g·k (radius 6 → 13×13 taps; fold it into 4 symmetric weights per ring to save fetches). Follow the paper's update form exactly; α is a small velocity damping (≈ 0.3–1 /s). Works fine in a fragment shader on GL 4.1. Optionally add the surface-tension term (ω² = g·k + (σ/ρ)·k³) in the kernel so the shortest ripples run fast and ring outward ahead of the swell.
- Use a **smaller field with finer texels** near the camera for the clicks (for example 32 m with 512² → 6 cm texels), or a second high-resolution field only around the clicked point if performance requires.
- **Splats**: narrow (σ ≈ 0.08–0.15 m), shallow (1–3 cm), applied as a **downward velocity impulse** over 1–2 steps, not as a height jump. Lantern bob splats likewise small.
- Keep the field's absorbing edges, re-centering, and lantern readback working; `--ripple-check` must still pass (update its tolerance only if the new scheme needs it, and explain why in `NOTES.md`).
- In the water shader, ripple normals should use the finer texels and feed their slope variance into σ² (Step 1) when they get too small to see.
- **Accept when**: a click makes a fast-spreading **train of several thin concentric rings** with the outer rings moving faster and getting wider, the center settles in about 2–4 s, nothing looks like one big bouncing blob, and lanterns near the click bob a little. Save a frame sequence (e.g. 0.3 s, 1 s, 2 s after a click with `--splat`) as `docs/screenshots/ripple_after_*.png`.

### General requirements for all steps
- All new settings go in `Params` and get controls in the ImGui **Waves** / **Rendering** sections (roughness, detail strength, spectrum wind speed, horizon fog).
- Keep ≥ 60 FPS at 1280×720 with 200 lanterns; measure and record in `NOTES.md`.
- Save before/after screenshots: `docs/screenshots/ocean_before.png`, `ocean_after.png` (reference camera) and `ocean_after_high.png` (high view). Compare the after shot with the reference photo.
- Keep `--wave-check` and `--ripple-check` passing; no warnings; no TODOs.
- Update `docs/report.md` (rendering section) and `NOTES.md`.

---

## 4. Sources

- E. Bruneton, F. Neyret, N. Holzschuch. *Real-time Realistic Ocean Lighting using Seamless Transitions from Geometry to BRDF*. Computer Graphics Forum 29(2), 2010. https://evasion.inrialpes.fr/Publications/2010/BNH10 · https://hal.archives-ouvertes.fr/inria-00443630v3
- J. Tessendorf. *Simulating Ocean Water*. SIGGRAPH course notes. https://jtessen.people.clemson.edu/reports/papers_files/coursenotes2004.pdf
- C. Johanson. *Real-time water rendering – introducing the projected grid concept*. MSc thesis, Lund University, 2004. https://fileadmin.cs.lth.se/graphics/theses/projects/projgrid/
- M. Finch. *Effective Water Simulation from Physical Models*. GPU Gems, chapter 1. https://developer.nvidia.com/gpugems/gpugems/part-i-natural-effects/chapter-1-effective-water-simulation-physical-models
- E. Darles et al. *A Survey of Ocean Simulation and Rendering Techniques in Computer Graphics*. 2011. https://arxiv.org/pdf/1109.6494
- T. Gamper. *Ocean Surface Generation and Rendering*. MSc thesis, TU Wien, 2018 (JONSWAP spectrum, real-time FFT). https://www.cg.tuwien.ac.at/research/publications/2018/GAMPER-2018-OSG/GAMPER-2018-OSG-thesis.pdf
