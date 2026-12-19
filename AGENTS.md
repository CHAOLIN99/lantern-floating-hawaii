# AGENTS.md: lantern-floating-hawaii

Agent instructions (`CLAUDE.md` is a symlink to this file). Budget: 120 lines, checked in CI. Only what the code does not tell you.

Real-time floating-lantern scene (CS 655): C++17, OpenGL 4.1 core, GLSL `#version 410 core`, macOS on Apple Silicon; the same renderer runs in the browser as WebAssembly + WebGL 2 inside a static React + TypeScript site (`web/`, GitHub Pages).

## Commands

```bash
cmake -S . -B build && cmake --build build              # desktop build
ctest --test-dir build --output-on-failure              # all tests (GPU + window session)
ctest --test-dir build -R "cli_rejects|param_schema"    # the subset CI runs (no GPU)
./build/lanterns --screenshot out.png --frames 240 --no-ui --camera lantern --window 640x360
cd web && npm run build && npm run test:e2e             # site: needs the wasm renderer (docs/development.md "Web build")
```

Everything else (controls, flags, web build, profiling): [docs/development.md](docs/development.md).

## Boundaries (stop and ask first)

- **Procedural only.** Detail comes from C++ geometry and shader math/noise, never image textures or AI-generated images. `assets/reference/` photos are for comparing the look only.
- **No new dependencies.** Approved: GLFW, GLM, Dear ImGui, `stb_image_write`, vendored GLAD.
- **Browser port** (`web/`, the Emscripten build, WebGL paths): read [docs/web-port-rules.md](docs/web-port-rules.md) first. Adapt the existing renderer, never rewrite or fake it; the site stays static (no backend). Its §16 approval gates cover changes nobody asked for.
- **Site colours:** only `--palette-blue/sky/mist/cream` and `--palette-blue-deep` in `web/src/styles.css`. The rendered scene keeps its own colours.
- Never invent parameters, screenshots, measurements or deployment results.

## Where things live

- Tunables: `src/Params.h` (one struct per UI section), an entry in `src/ui/ParamSchema.cpp` (label, range, format; also feeds the web panel) and an `edit(...)` call in `src/ui/DebugUI.cpp`. Lantern proportions: `src/sim/LanternShape.h`. Constants the shaders need are mirrored in `shaders/common/lantern.glsl` with a "matches ..." comment: change both.
- One instanced unit mesh per lantern (`src/render/LanternRenderer.cpp`): board, frame and candle first, then cord and flowers. The reflection pass draws only the first range (`solidCoreCount_`), so new small details go after that count is recorded.
- Material ids: `kMat*` in `LanternRenderer.cpp` = `LANTERN_MAT_*` in `lantern.glsl`. Keep them in sync.
- Flower placement uses a fixed hash sequence, so screenshots stay deterministic.

## Gotchas

- Shaders load at runtime from the absolute `shaders/` path baked in at configure time: an old binary reads the current shaders. Capture baseline renders before editing shaders, or build the old commit separately (`git archive <commit> | tar -x -C <dir>`).
- Take shader derivatives (`fwidth`, `dFdx`) only in uniform control flow. Release GL objects before the context dies. Don't silently clamp invalid input.
- Timing: screenshot mode turns vsync off and prints `[Perf]` / `[GPU]` at exit. Frame times swing by several ms between identical runs; compare per-pass GPU times, alternate runs of separately built commits, and don't build or render during a timing run.

## How to work

- **One visual detail at a time.** Build it, then show before/after screenshots from the same frame and camera (`--camera lantern`, plus `--camera reference` for the wide view) before the next one.
- **Write the least code that does it.** No unrequested features, no abstractions for one-time code, no error handling for impossible cases. Search for an existing helper first; match the surrounding style.
- **Comments say why** and stay true. When a change makes a comment, doc line or report paragraph stale, fix it in the same change. No dead code or duplicated math.
- Scratch renders go under `build/` (gitignored), never the repo root.

## Done means

- **Refactor proof:** screenshot mode is pixel-deterministic (each frame steps 1/60 s; the ImGui panel must be hidden). Compare md5s of before/after renders from the `lantern`, `reference` and `high` cameras and a `--flow-arrows --trails` view at `--window 640x360`. A one-pixel, one-level difference after a shader edit is compiler rounding.
- Report the commands that ran and what they printed; say what was not checked (for example motion, or only still frames). Never claim a check passed unless it ran.
- Commit and push only when asked. Work on a branch; changes reach `main` (protected) through a PR with the template (verification receipts, what was NOT checked, AI assistance) and green CI. Never force-push.
