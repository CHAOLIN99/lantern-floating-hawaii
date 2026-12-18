// Loads the C++ renderer (WebAssembly, built from this repository by Emscripten) once per page and
// tracks its state. The page half of the contract in src/platform/PageHooks.h lives here.
//
// The renderer is one Emscripten program with one global `Module`: it is started at most once and
// is never torn down while the page lives. Leaving the live-render page pauses its main loop instead.

export type RendererState =
  | { kind: 'idle' }
  | { kind: 'loading'; detail: string }
  | { kind: 'running' }
  | { kind: 'paused' }
  | { kind: 'unsupported'; reason: string }
  | { kind: 'error'; message: string; log: readonly string[] }
  | { kind: 'stopped'; code: number; log: readonly string[] }
  | { kind: 'context-lost' };

// The part of Emscripten's Module object this page sets or reads. Hooks are named in
// src/platform/PageHooks.h; the rest is standard Emscripten.
interface EmscriptenModule {
  canvas: HTMLCanvasElement;
  arguments: string[];
  locateFile: (path: string) => string;
  print: (text: string) => void;
  printErr: (text: string) => void;
  setStatus: (text: string) => void;
  onRuntimeInitialized: () => void;
  onAbort: (what: unknown) => void;
  onLanternsExit: (code: number) => void;
  _lanterns_pause?: () => void;
  _lanterns_resume?: () => void;
  _lanterns_set_ui_top_inset?: (points: number) => void;
  // Standard Emscripten; exported for the settings calls (EXPORTED_RUNTIME_METHODS in CMakeLists.txt).
  ccall?: (name: string, returnType: 'string' | 'number', argTypes: CallArgType[], args: CallArg[]) => unknown;
}

type CallArgType = 'string' | 'number';
type CallArg = string | number;

declare global {
  interface Window {
    Module?: EmscriptenModule;
  }
}

// The canvas follows this element's size (--canvas-container).
export const STAGE_ID = 'renderer-stage';
const LOG_LIMIT = 200;

let state: RendererState = { kind: 'idle' };
const listeners = new Set<() => void>();
const log: string[] = [];
let module: EmscriptenModule | null = null;
let wantRunning = true;
let uiTopInset = 0; // CSS pixels of the canvas top covered by the page header
const MAX_UI_TOP_INSET = 4096; // matches kMaxUiTopInset in src/platform/PageHooks.cpp

function setState(next: RendererState): void {
  state = next;
  for (const listener of listeners) listener();
}

function remember(text: string): void {
  log.push(text);
  if (log.length > LOG_LIMIT) log.shift();
}

export function subscribe(listener: () => void): () => void {
  listeners.add(listener);
  return () => listeners.delete(listener);
}

export function getState(): RendererState {
  return state;
}

// Why the browser cannot run the renderer at all, or null. The renderer itself checks the WebGL 2
// extensions it needs and stops with a message if one is missing (that arrives as 'stopped').
function unsupportedReason(): string | null {
  if (typeof WebAssembly !== 'object') return 'This browser does not support WebAssembly.';
  const probe = document.createElement('canvas').getContext('webgl2');
  if (!probe) {
    // WebGL 1 without 2 means an old browser; neither usually means graphics acceleration is off or
    // the browser has blocked this GPU (Chrome no longer falls back to software WebGL).
    const webgl1 = document.createElement('canvas').getContext('webgl');
    webgl1?.getExtension('WEBGL_lose_context')?.loseContext();
    return webgl1
      ? 'This browser provides WebGL 1 but not WebGL 2, which the renderer needs. Updating the browser usually adds it.'
      : 'This browser has WebGL turned off, or has blocked it for this graphics card.';
  }
  // Free the probe now: browsers cap the number of live WebGL contexts per page.
  probe.getExtension('WEBGL_lose_context')?.loseContext();
  return null;
}

// Starts the renderer into `canvas`, whose parent must be the #renderer-stage element. Calling it
// again (React Strict Mode replays effects) does nothing.
export function startRenderer(canvas: HTMLCanvasElement): void {
  if (state.kind !== 'idle') return;
  const reason = unsupportedReason();
  if (reason) {
    setState({ kind: 'unsupported', reason });
    return;
  }
  setState({ kind: 'loading', detail: 'Downloading the renderer…' });

  // Keystrokes aimed at the rest of the site must not reach the renderer, which listens on the whole
  // document. This listener is added before the renderer's, so it runs first. (The GLFW port also
  // listens for copy/cut/paste on the document. Its onPaste, in emscripten's cache at
  // ports/contrib.glfw3/src/js/lib_emscripten_glfw3.js, only calls preventDefault when no other
  // element has focus. It leaves them alone while another element, such as a settings field, has
  // the focus, and only hands their text to its own clipboard.)
  document.addEventListener('keydown', (e) => {
    if (e.target !== canvas) e.stopImmediatePropagation();
  });

  canvas.addEventListener('webglcontextlost', () => {
    // The renderer does not rebuild its GPU resources, so a lost context means reloading the page.
    module?._lanterns_pause?.();
    setState({ kind: 'context-lost' });
  });

  const base = `${import.meta.env.BASE_URL}renderer/`;
  module = {
    canvas,
    // The page's own control panel replaces the ImGui one, which F1 still shows.
    arguments: ['--canvas-container', `#${STAGE_ID}`, '--no-ui'],
    locateFile: (path) => base + path,
    print: (text) => remember(text),
    printErr: (text) => {
      remember(text);
      console.error(text);
    },
    setStatus: (text) => {
      if (text && state.kind === 'loading') setState({ kind: 'loading', detail: text });
    },
    onRuntimeInitialized: () => {
      // Emscripten calls main() right after this returns, and main() starts the main loop. Wait for
      // it, so a pause requested meanwhile (the visitor already left the page) reaches a real loop.
      // If main() fails instead, onLanternsExit has already moved the state on.
      setTimeout(() => {
        if (state.kind !== 'loading') return;
        setState({ kind: 'running' });
        applyUiTopInset();
        if (!wantRunning) pauseRenderer();
      }, 0);
    },
    // A lost context explains whatever fails after it, so its message stays on screen.
    onAbort: (what) => {
      if (state.kind === 'context-lost') return;
      setState({ kind: 'error', message: `The renderer aborted: ${String(what)}`, log: [...log] });
    },
    onLanternsExit: (code) => {
      if (state.kind === 'context-lost') return;
      setState({ kind: 'stopped', code, log: [...log] });
    },
  };
  window.Module = module;

  const script = document.createElement('script');
  script.src = `${base}lanterns.js`;
  script.async = true;
  script.onerror = () => {
    setState({ kind: 'error', message: `Could not load ${script.src}.`, log: [] });
  };
  document.body.appendChild(script);
}

function applyUiTopInset(): void {
  if (state.kind === 'running' || state.kind === 'paused') module?._lanterns_set_ui_top_inset?.(uiTopInset);
}

// Tells the renderer how much of the canvas top the page header covers, so its own toolbar and
// panel start below it. Remembered until the renderer is running.
export function setRendererTopInset(points: number): void {
  if (!Number.isFinite(points) || points < 0 || points > MAX_UI_TOP_INSET) {
    throw new RangeError(`setRendererTopInset: ${points} is outside 0..${MAX_UI_TOP_INSET}`);
  }
  uiTopInset = points;
  applyUiTopInset();
}

export function pauseRenderer(): void {
  wantRunning = false;
  if (state.kind !== 'running' || !module?._lanterns_pause) return;
  module._lanterns_pause();
  setState({ kind: 'paused' });
}

export function resumeRenderer(): void {
  wantRunning = true;
  if (state.kind !== 'paused' || !module?._lanterns_resume) return;
  module._lanterns_resume();
  setState({ kind: 'running' });
}

// Whether the settings calls can be made: the renderer has started its main loop and not stopped.
export function rendererAcceptsCalls(): boolean {
  return state.kind === 'running' || state.kind === 'paused';
}

// Calls an exported C function (src/platform/PageHooks.h) and checks the type of its answer.
export function callRenderer(name: string, returnType: 'string', argTypes: CallArgType[], args: CallArg[]): string;
export function callRenderer(name: string, returnType: 'number', argTypes: CallArgType[], args: CallArg[]): number;
export function callRenderer(
  name: string,
  returnType: 'string' | 'number',
  argTypes: CallArgType[],
  args: CallArg[],
): string | number {
  if (!rendererAcceptsCalls() || !module?.ccall) throw new Error(`${name}: the renderer is not running`);
  const result = module.ccall(name, returnType, argTypes, args);
  if (typeof result === 'string' && returnType === 'string') return result;
  if (typeof result === 'number' && returnType === 'number') return result;
  throw new Error(`${name} returned ${typeof result}, not ${returnType}`);
}
