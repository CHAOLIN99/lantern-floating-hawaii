import { useEffect, useRef, useSyncExternalStore } from 'react';
import {
  STAGE_ID,
  getState,
  pauseRenderer,
  resumeRenderer,
  startRenderer,
  subscribe,
  type RendererState,
} from './renderer';

// The live renderer's canvas. It is mounted once for the whole site (outside the routes) so the
// WebAssembly module and its GL context survive page changes; `active` shows it and runs its loop.
export function RendererStage({ active }: { active: boolean }) {
  const canvasRef = useRef<HTMLCanvasElement>(null);
  const state = useSyncExternalStore(subscribe, getState);

  useEffect(() => {
    if (active && canvasRef.current) startRenderer(canvasRef.current);
    if (active) resumeRenderer();
    else pauseRenderer();
  }, [active]);

  return (
    <section className="stage" hidden={!active} aria-label="Live render">
      <div id={STAGE_ID} className="stage-canvas">
        <canvas
          ref={canvasRef}
          id="canvas"
          tabIndex={0}
          aria-label="Floating lantern scene. Click it to use the mouse and keyboard controls."
          // The GLFW port only focuses the canvas on a click when it believes the window lost focus,
          // which it misses after focus moved to another page element; the keys need the focus.
          onPointerDown={(e) => e.currentTarget.focus()}
          onContextMenu={(e) => e.preventDefault()}
        />
      </div>
      <StatusOverlay state={state} />
    </section>
  );
}

function StatusOverlay({ state }: { state: RendererState }) {
  switch (state.kind) {
    case 'idle':
    case 'running':
    case 'paused':
      return null;
    case 'loading':
      return (
        <div className="stage-status" role="status">
          <p>{state.detail}</p>
        </div>
      );
    case 'unsupported':
      return (
        <div className="stage-status" role="alert">
          <h2>The live render cannot run here</h2>
          <p>{state.reason}</p>
        </div>
      );
    case 'context-lost':
      return (
        <div className="stage-status" role="alert">
          <h2>The graphics context was lost</h2>
          <p>The browser took the GPU away from this page (for example after a driver reset).</p>
          <button type="button" onClick={() => window.location.reload()}>
            Reload the page
          </button>
        </div>
      );
    case 'error':
    case 'stopped':
      return (
        <div className="stage-status" role="alert">
          <h2>The renderer stopped</h2>
          <p>{state.kind === 'error' ? state.message : `It exited with code ${state.code}.`}</p>
          {state.log.length > 0 && (
            <>
              <p>Its last messages:</p>
              <pre>{state.log.slice(-12).join('\n')}</pre>
            </>
          )}
        </div>
      );
  }
}
