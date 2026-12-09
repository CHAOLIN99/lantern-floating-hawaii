# AGENTS.md

Instructions for coding agents (Claude Code reads this through the `CLAUDE.md` symlink). Keep it under 200 lines.

Real-time floating-lantern scene (CS 655): C++17, OpenGL 4.1 core, GLSL `#version 410 core`, macOS on
Apple Silicon. Build, run and test commands are in [docs/development.md](docs/development.md) (README.md covers only the website); milestone history is in
[docs/history/NOTES.md](docs/history/NOTES.md).

## Anti-slop rules (binding)

The browser port (C++ renderer → WebAssembly + WebGL 2, inside a static React + TypeScript site on
GitHub Pages) and every other change follow [docs/web-port-rules.md](docs/web-port-rules.md). Its
core: adapt the existing renderer, never rewrite or fake it; keep the site static (no backend); never
invent parameters, screenshots, measurements or deployment results; verify the actual pixels and say
what was not checked. Its stop-and-ask gates (§16) cover changes nobody asked for: a renderer change
the user requested, made one detail at a time as below, is already approved. The site's UI uses only
the four-color palette the user chose, `#3368A0`, `#66A3BF`, `#C8DFDB`, `#F2EFE7` (defined once as CSS
variables), plus one approved derived shade, `--palette-blue-deep` (20% `#3368A0` in black) for the header
and canvas frame; the rendered scene keeps its own colors.

Read [docs/web-port-rules.md](docs/web-port-rules.md) before any change to the browser port (`web/`, the Emscripten build, or WebGL paths).

## How we work

- **Everything is procedural.** Detail comes from geometry built in C++ and from shader math and noise,
  never from image textures or AI-generated images. Reference photos (`assets/reference/`) are only
  for comparing the look.
- **One detail at a time.** Pick one visual step, build it, then show before/after screenshots from
  the same frame and camera (usually `--camera lantern`, plus `--camera reference` for the wide view)
  before moving on. Close-up crops help when the change is small.
- **Smallest change that does the job.** No new dependencies without asking: GLFW, GLM, Dear ImGui,
  `stb_image_write` and the vendored GLAD are the approved ones. Don't silently clamp invalid input.
  Release GL objects before the context dies. Take shader derivatives (`fwidth`, `dFdx`) only in
  uniform control flow.
- **Comments say why, and stay true.** When a change makes a comment, doc line or report paragraph
  stale, fix it in the same change. Don't leave dead code or duplicate math behind.
- **Tunables** live in `src/Params.h` (one struct per UI section) with a slider in `src/ui/DebugUI.cpp`.
  Lantern proportions live in `src/sim/LanternShape.h`. Constants the shaders need are mirrored in
  `shaders/common/lantern.glsl` with a "matches ..." comment.

## Lantern renderer notes

- One instanced unit mesh per lantern (`src/render/LanternRenderer.cpp`). The solid mesh holds the
  board, frame and candle first, then the cord and flowers. The mirrored reflection pass draws only the
  first range (`solidCoreCount_`), so new small details go after `solidCoreCount_` is recorded.
- Material ids are `kMat*` in `LanternRenderer.cpp` and `LANTERN_MAT_*` in `lantern.glsl`; keep them
  in sync.
- Flower placement uses a fixed hash sequence, so screenshots stay deterministic.

## Verifying a change

- Build and test: `cmake --build build`, then `ctest --test-dir build --output-on-failure` (needs a GPU
  and a window session).
- **Screenshot mode is pixel-deterministic** (`--screenshot out.png --frames N --no-ui`; each frame
  steps the sim by exactly 1/60 s, and the ImGui panel must be hidden). To prove a refactor changes
  nothing, compare the md5 of before/after renders from the `lantern`, `reference` and `high` cameras
  and a `--flow-arrows --trails` view at `--window 640x360`. A one-pixel, one-level difference after a
  shader edit is compiler rounding, not a change.
- Shaders load at runtime from the absolute `shaders/` path baked in at configure time, so an old binary
  reads the current shaders. Capture baseline renders before editing shaders, or build the old commit
  separately (`git archive <commit> | tar -x -C <dir>`, then configure and build there).
- **Timing:** screenshot mode turns vsync off and prints `[Perf]` and `[GPU]` lines at exit. Compare
  versions by building each commit separately and alternating runs with `--camera reference
  --lanterns 200|500|2000 --frames 400`. This machine's frame times swing by several ms between
  identical runs, so trust per-pass GPU times (for example the reflection pass) over small frame-time
  differences. Don't rebuild or render while a timing run is going.
- Never claim a check passed unless it ran. Say what wasn't checked (for example motion, or only
  still frames).

## Git

- Work on a branch or worktree. Commit only when asked.
- Merge into `master` locally with `git merge --no-ff <branch> -m "Merge branch '<branch>': <summary>"`.
- Push to GitHub only when asked, and never force-push.
- Don't commit local reference images or scratch screenshots (for example `lan.png` at the repo root).

## Reporting

End a change with: summary, compatibility, dependency/build impact, renderer–shader interface impact,
verification (what ran, and the results), visual result (screenshots), and risks.
