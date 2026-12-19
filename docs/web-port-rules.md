# AI Agent Slop-Restriction Rules — Static WebAssembly Renderer Portfolio

**Project:** Existing C++17/GLSL renderer adapted to a static React + TypeScript website using Emscripten and WebGL 2.  
**Applies to:** C++17, GLSL 4.10 / GLSL ES 3.00, TypeScript/TSX, CSS, HTML, CMake, Bash, YAML, JSON, Markdown, WebAssembly, generated glue, and media artifacts.

This is a strict project-specific policy for AI coding agents. The goal is to adapt the existing renderer to the browser without replacing it, faking its behavior, or weakening verification.

## 1. Non-negotiable principles

1. Preserve the existing renderer. The browser port is an adaptation, not a rewrite.
2. Keep responsibilities separate: C++ owns simulation/rendering; GLSL owns GPU calculations; React/TypeScript owns pages and controls; Emscripten generates WebAssembly and glue.
3. Keep the deployed site static. No backend, database, Node server, or server-side API.
4. Do not invent parameters, simulation behavior, screenshots, benchmark results, browser support, or deployment success.
5. Prefer the smallest correct change. No broad rewrites, speculative abstractions, or unnecessary dependencies.
6. Generated Emscripten glue and `.wasm` files are build outputs. Never hand-edit them.
7. A successful TypeScript build is not proof that the renderer loads, shaders compile, controls work, or pixels are correct.
8. Treat visual changes as renderer behavior changes and disclose them.

If a request conflicts with this contract, stop and explain the conflict.

## 2. Architecture and ownership

| Layer | Technology | Responsibility |
|---|---|---|
| Renderer | C++17 | Simulation, lanterns, ocean, fire, scene state, render orchestration |
| Shaders | Existing GLSL 4.10 adapted to GLSL ES 3.00 | GPU calculations and visual output |
| Browser module | Emscripten-generated WebAssembly and JS glue | Compiled renderer execution |
| Website | TypeScript + TSX + React | Three pages, navigation, controls, before/after slider, bridge client |
| Styling | CSS | Layout and shared four-color palette |
| Shell | Minimal HTML | Page entry point |
| Build | CMake + Emscripten | Native and web build profiles |
| Automation | Bash, ffmpeg, GitHub Actions YAML | Historical builds, captures, compression, CI/deploy |
| Content/config | JSON + Markdown | Parameter schema, package/TS config, journey chapters and reference cards |

### Boundary rules

- C++ remains the canonical implementation of simulation and renderer behavior.
- React must not reimplement lantern, ocean, fire, lighting, or simulation logic.
- TypeScript validates user input and calls the bridge; it is not a second renderer state engine.
- GLSL remains responsible for shader calculations. Do not move shader math to the CPU to avoid investigating a browser issue.
- Emscripten owns generated glue and WebAssembly output.
- GitHub Pages is static hosting. Do not assume server rewrites or a backend.
- If the repository differs from this plan, inspect and report the discrepancy; do not invent files or claim planned features already exist.

## 3. Scope control

### Allowed when necessary

- A small parameter schema and narrow C++/JavaScript bridge.
- Web-only shims isolated behind the web build profile.
- A separate CMake web target while preserving the desktop target.
- Deterministic GLSL ES 3.00 adaptation and targeted browser fixes.
- React/TypeScript pages, navigation, control panel, and comparison UI.
- Bash scripts for historical commit builds and media processing.
- A least-privilege GitHub Actions workflow for static deployment.

### Not allowed without explicit approval

- Rewriting the renderer in JavaScript/TypeScript or replacing it with a canned WebGL demo.
- Introducing Three.js, Babylon.js, WebGPU, or another renderer.
- Adding a backend, database, Node server, Python service, or cloud API.
- Replacing the shader system or changing renderer architecture for convenience.
- Adding state-management, UI, CSS, or animation frameworks without a demonstrated need.
- Removing or weakening the native desktop build.
- Changing the approved visual identity or four-color palette.

## 4. C++17 and Emscripten rules

- Keep the project within C++17. Do not introduce C++20/23 features.
- Preserve the existing native desktop target and behavior.
- Keep web-only code isolated with explicit target definitions or a small compatibility layer. Do not scatter platform `#ifdef`s through unrelated simulation logic.
- Do not duplicate renderer/simulation code into a web implementation.
- Preserve ownership, lifetime, threading, and resource assumptions unless a specific browser constraint requires a documented change.
- Never add fake stubs that return success while skipping real rendering.
- Define the bridge contract before wiring UI controls.
- Expose only required operations: initialization, resize, parameter updates, lifecycle controls, and approved read-only state.
- Do not expose arbitrary C++ internals or raw pointers to JavaScript.
- Validate bridge inputs on both sides: finite numbers, ranges, enums, array lengths, and supported parameter names.
- Define ownership/lifetime for buffers, strings, callbacks, and handles crossing the boundary.
- Avoid repeated cross-language calls inside per-pixel, per-vertex, or inner simulation loops; batch updates.
- Make initialization, shutdown, resize, and failure states explicit. Avoid duplicate initialization.
- Do not assume the WebAssembly module is ready merely because React mounted.
- Use the selected Emscripten version and explicit build flags; do not silently upgrade.
- Export only required symbols and runtime methods.
- Do not enable pthreads/shared memory without verifying cross-origin isolation and browser support.
- Make asset paths, preload behavior, memory settings, and filesystem assumptions explicit.
- Do not hand-edit generated glue or `.wasm`; change source/build settings and regenerate.
- Do not commit generated outputs unless repository policy explicitly requires them.

## 5. GLSL 4.10 to GLSL ES 3.00 rules

Shader conversion is a semantic migration, not a version-string substitution.

- Existing `#version 410 core` shaders are the source of truth.
- Browser target is GLSL ES 3.00 on WebGL 2.0, not WebGL 1 / GLSL ES 1.00.
- Do not pass desktop GLSL directly to a WebGL shader compiler.
- Do not assume changing the version directive completes the port.
- Preserve coordinate spaces, matrix conventions, normal transforms, lighting equations, texture semantics, color-space assumptions, and precision intent.
- Handle precision declarations, stage input/output qualifiers, texture functions, built-ins, and unsupported desktop features deliberately.
- Do not use broad regex replacements that can alter comments, identifiers, layout declarations, or unrelated syntax.
- Keep desktop and web shader variants synchronized; avoid independent forks that drift.
- Make runtime conversion deterministic, testable, and inspectable if conversion happens at load time.
- Compile each shader stage and link each program on the actual WebGL 2 path.
- Verify stage interfaces, types, array sizes, interpolation qualifiers, uniforms, attributes, samplers, texture units, framebuffer formats, and vertex layouts against host code.
- Treat missing required uniforms/attributes as errors; explicitly mark optional ones.
- Do not assume desktop OpenGL extensions or formats exist in WebGL 2.
- Do not lower precision or change visual constants as a cargo-cult fix.
- Check gamma/color-space behavior, normal orientation, depth, blending, derivatives, mipmaps, banding, flicker, and temporal stability.
- Shader compile success is not proof of visual equivalence.

## 6. TypeScript and React rules

Most new application code belongs here, but the website must remain a thin presentation/control layer.

### TypeScript

- Keep strict TypeScript settings enabled. Do not disable strictness or use `any` to silence errors.
- Model the bridge with explicit interfaces and typed success/error results.
- TypeScript types do not validate runtime JSON or WebAssembly boundary values; validate them.
- Avoid non-null assertions and broad casts unless the invariant is proven locally.
- Keep parameter names, types, defaults, ranges, units, and labels tied to one canonical schema where practical.
- Do not duplicate parameter definitions across components.
- Keep UI state distinct from renderer state and define synchronization explicitly.
- Do not add a global state library for a small site without demonstrated complexity.

### React

- Use functional components and hooks consistent with the installed React version.
- Keep pages, navigation, control panel, slider, canvas, and content cards focused.
- Keep renderer lifecycle out of components that remount frequently.
- Prevent duplicate WebAssembly initialization from rerenders or development Strict Mode effect replay.
- Clean up event listeners, observers, animation loops, and callbacks on unmount.
- Do not recreate the WebAssembly instance when a control changes.
- Keep expensive rendering/media work out of React render functions.
- Use stable keys; do not use array indexes for reorderable content.
- Do not mirror every state value into another state value with effects when it can be derived.
- Do not suppress hook dependency warnings without explaining the invariant.
- Provide explicit loading, error, unsupported-browser, and context-lost states.

### Browser lifecycle and comparison slider

- Handle module load, renderer initialization, resize, visibility changes, animation scheduling, teardown, and WebGL context loss deliberately.
- Avoid multiple requestAnimationFrame loops.
- Handle device-pixel ratio and canvas CSS size; do not assume a fixed canvas dimension.
- Avoid repeated expensive canvas reallocations on minor layout changes.
- Define precisely what “before” and “after” mean: different commits, renderer states, or media files.
- For fair comparisons, match camera, resolution, aspect ratio, scene parameters, and capture time/state.
- Slider movement must change only the reveal boundary, not renderer state.
- Support pointer, touch, keyboard, accessible labels, and a non-drag alternative.
- Do not label unrelated or differently configured images as a controlled comparison.

## 7. Parameter schema contract

The schema is a cross-language API, not just a list of UI labels. Each parameter should define, as applicable:

- stable identifier, label, description, and group;
- value type, default, min/max, step, and units;
- enum values;
- whether it is safe to update live;
- whether it requires renderer reinitialization;
- schema version/compatibility marker.

Rules:

- Never invent controls for parameters that do not exist in C++.
- Never allow UI values the renderer cannot represent.
- Validate values in both TypeScript and C++.
- Keep defaults consistent; prefer one canonical/generated source over hand-maintained copies.
- Define handling for unknown schema versions. Fail visibly instead of guessing.
- Do not casually rename parameter IDs; IDs are API identifiers.
- Test defaults, min/max, invalid values, NaN, infinity, and enum boundaries.
- Do not expose internal/debug values as polished controls unless intended.

## 8. CSS, HTML, content, and accessibility

- Define the four-color palette once using shared CSS variables. Do not scatter literal palette values.
- Preserve responsive layout, semantic HTML, accessible labels, visible focus, keyboard navigation, sufficient contrast, and reduced-motion support.
- Use buttons and links rather than clickable `div`s.
- Keep the HTML shell minimal; React owns application UI.
- Avoid CSS frameworks, broad selectors, `!important`, and decorative animation without a concrete reason.
- Do not remove accessibility features to simplify styling.
- Treat `docs/history/NOTES.md`, `docs/report.md`, and `docs/research/` as source material for journey chapters/reference cards.
- Do not invent historical claims, research conclusions, dates, citations, or quotations.
- Preserve attribution and distinguish tentative notes from established facts.
- Keep content separate from component logic where the project expects Markdown/data files.
- Sanitize HTML-capable Markdown paths; do not render untrusted raw HTML.
- Do not use visual polish to disguise missing functionality.

## 9. Historical builds and media scripts

The Bash workflow (`scripts/capture-journey.sh`) builds old commits and renders before/after screenshots, with image compression. This is a high-risk evidence path.

- Build the exact requested Git commit, not the current tree with an old label.
- Record commit hash, toolchain version, build profile, shader revision, and scene settings for every capture.
- Never silently substitute a nearby commit.
- Use isolated worktrees/temp directories. Never reset, clean, or overwrite the user's active working tree.
- Avoid destructive `git clean -xfd` or broad `rm -rf` on user-controlled paths.
- Quote shell variables, handle spaces, and use cleanup traps.
- Fail loudly on build/render/capture failure. Never package stale screenshots as fresh output.
- Keep before/after camera, resolution, aspect ratio, parameters, and capture timing equivalent.
- Include metadata so captures can be reproduced.
- Do not edit images to hide artifacts or imply a result the renderer did not produce.
- Verify output files exist, are non-empty, decode, and match the expected commit.
- Compression must preserve intended dimensions/quality; retain originals when needed.
- For ffmpeg, record/check version, make codec/quality/frame-rate/scaling/pixel-format explicit, never overwrite source media without approval, and probe/decode outputs.
- Successful encoding is not proof of visual correctness.

## 10. CMake and build rules

- Preserve the native desktop build.
- Add an isolated web profile/target; do not globally apply Emscripten flags to native targets.
- Keep C++17 explicit.
- Keep platform-specific compiler/linker options scoped to the appropriate target.
- Make output paths predictable and avoid absolute machine-specific paths.
- Do not download dependencies on every compile unless the existing design explicitly requires it.
- Keep dependency versions reproducible.
- Fail clearly when the Emscripten toolchain is unavailable.
- Ensure native and web targets can be configured independently.
- A successful configure is not a successful build; verify both targets after relevant changes.

## 11. Static hosting and GitHub Actions

- The deployed website is static; do not assume a runtime server.
- Ensure asset, route, and `.wasm` paths respect the GitHub Pages base path/repository subpath.
- Avoid root-absolute asset paths unless deployment config supports them.
- Plan SPA navigation/refresh behavior for static hosting; GitHub Pages does not provide arbitrary server rewrites.
- Keep secrets out of frontend bundles, JSON, logs, and Git history.
- Use least-privilege workflow permissions.
- Pin third-party Actions to reviewed versions or immutable SHAs per repository policy.
- Avoid privileged deployment credentials in untrusted pull-request contexts.
- Deploy only after build and validation succeed.
- Check the artifact contains HTML, JS/CSS, `.wasm`, shaders/assets, and content.
- A green workflow is not proof the live site works; smoke-test the Pages URL when available.

## 12. YAML, JSON, dependencies, and toolchain

- Keep JSON valid and schemas explicit; validate parameter JSON against a declared schema or runtime validator.
- Avoid duplicating config values across package scripts, CMake, workflow YAML, and source.
- Keep package scripts transparent; no misleading success wrappers.
- Treat workflow changes as security-sensitive.
- Do not install or upgrade Emscripten, CMake, Node, React, TypeScript, or packages without checking selected versions and compatibility.
- Do not run broad system package upgrades as project setup.
- Keep browser dependencies minimal; distinguish development and runtime dependencies.
- Node may be used as an approved build tool, but the deployed site must not require a Node server.
- Record meaningful toolchain changes and align CI versions.
- Never claim a tool is installed unless checked.

## 13. Explicitly prohibited AI slop

An agent must not:

- Rewrite the C++ renderer in TypeScript or replace it with a canned WebGL scene.
- Replace real simulation output with a still image, video, gradient, or mock canvas while claiming the renderer works.
- Stub bridge calls so controls look interactive but do not affect C++.
- Invent parameters or fake live values.
- Hand-edit generated Emscripten glue or `.wasm`.
- Treat a GLSL version-string replacement as a complete shader port.
- Apply blind regex shader rewrites.
- Remove shader features or lower precision without documenting consequences.
- Add a backend, database, API server, or runtime Node service.
- Add another graphics engine or major framework without approval.
- Build only the React shell and claim the renderer is integrated.
- Treat CMake configure, native compile, Wasm compile, module instantiation, shader link, and visual correctness as interchangeable checks.
- Generate fake before/after images or reuse stale captures after failure.
- Compare different commits with different settings and call it fair.
- Hide runtime errors behind a success-looking fallback.
- Use `any`, `@ts-ignore`, disabled checks, or weakened compiler settings to conceal integration errors.
- Add unnecessary state, UI, CSS, or animation dependencies.
- Remove keyboard/accessibility behavior for convenience.
- Claim cross-browser support after testing one browser.
- Claim performance gains without repeatable measurements.
- Delete failing tests or visual baselines to get green CI.
- Let a test and the implementation share the same unverified assumption as their only proof.

A real renderer with a small honest interface is better than a polished mockup.

## 14. Required verification matrix

### Native regression
- Configure and build the existing desktop target.
- Run relevant tests or a known-good smoke scene.
- Confirm web shims did not alter native behavior.
- Inspect warnings/linker output.
- Compare native output to a trusted reference when renderer behavior changes.

### WebAssembly
- Configure the web profile with the selected Emscripten toolchain.
- Build the actual renderer target.
- Confirm `.wasm` and generated loader/glue exist and are non-empty.
- Inspect exported symbols/runtime methods.
- Verify asset and shader paths.
- Record toolchain version and flags.
- Do not substitute a mock module.

### Shaders
- Compile every browser shader as GLSL ES 3.00 on WebGL 2.
- Link required programs.
- Validate interfaces, uniforms, attributes, samplers, and framebuffers.
- Inspect browser shader logs.
- Render representative scenes and compare against native references.
- Test another browser/GPU combination when practical.

### React/TypeScript
- Run type checking and production build.
- Test loading, initialization, error, and teardown states.
- Confirm module initializes once and animation loops do not leak.
- Verify every visible control updates the intended renderer parameter.
- Test invalid/boundary parameter values.
- Test routes, responsive layout, keyboard behavior, and comparison slider.
- Inspect console and network errors.

### Historical media
- Verify exact commit hashes and isolated worktrees.
- Verify build/render exit codes.
- Decode images/videos and check metadata.
- Inspect visual alignment and comparison fairness.
- Ensure failed captures cannot be mistaken for fresh output.

### CI/deployment
- Validate workflow syntax and permissions.
- Confirm artifact contents and repository-subpath URLs.
- Smoke-test deployed site and direct route refresh.
- Report unverified deployment/browser combinations honestly.

If a toolchain, browser, GPU, or deployment environment is unavailable, name the exact checks that could not be performed.

## 15. Safe implementation order

1. Audit repository, C++/GLSL structure, native build, dependencies, tests, and working-tree changes.
2. Check selected Emscripten/CMake/Node/package-manager/browser/ffmpeg versions. Do not install or upgrade automatically.
3. Establish a native build and known-good reference capture.
4. Add the smallest isolated CMake/Emscripten target.
5. Adapt and validate GLSL ES 3.00 shaders.
6. Define and test the parameter schema and narrow bridge.
7. Load the actual Wasm renderer in a minimal browser canvas before building the full site.
8. Build the React pages, navigation, controls, and comparison UI against the proven bridge.
9. Integrate attributed Markdown source content.
10. Add safe historical capture and media scripts.
11. Add least-privilege CI and static deployment.
12. Test the deployed site end to end.

Do not build the full website around a bridge that has not been proven.

## 16. Approval gates

Stop and ask before:

- Changing simulation, lighting, ocean, fire, lantern, camera, timing, or other renderer semantics.
- Replacing the shader conversion strategy.
- Making an incompatible bridge or parameter-schema change.
- Adding a renderer, backend, database, or runtime service.
- Adding major frontend dependencies or CSS frameworks.
- Materially changing Emscripten/WebGL memory, threading, filesystem, or security settings.
- Removing/changing the native desktop target.
- Running destructive Git operations or overwriting reference captures.
- Installing/upgrading system toolchains or packages.
- Changing deployment permissions, secrets, domains, or Pages settings.
- Accepting visual regressions as intentional.
- Claiming browser compatibility/performance without adequate testing.

When stopping, state the risk, decision needed, and smallest next step.

## 17. Required final report

Every task must report:

**Scope:** What was requested, changed, and deliberately left untouched.

**Files:** Added/modified/deleted/generated files; whether build outputs are committed or ignored.

**Renderer integrity:** Whether native C++ behavior or shader semantics changed; whether desktop compatibility was checked.

**Browser integration:** Whether the real Wasm renderer loaded; whether bridge calls reached C++; which controls were verified; whether shader compile/link and visual output were checked.

**Verification:** Exact commands and results; browser/device combinations; whether historical captures used exact commits; whether CI and live Pages URL were checked.

**Limitations:** Missing toolchains, unavailable GPU/browser, untested devices, and known issues.

Never say “the web port works” if only the React shell builds. Never claim visual parity without a controlled comparison. Never say deployed without checking deployment.

## 18. Default agent mindset

The task is to bring an existing renderer to the browser, not replace it with a website-shaped imitation.

**Preserve the native renderer. Keep the browser boundary small. Convert shaders deliberately. Keep the site static. Verify the actual pixels.**
