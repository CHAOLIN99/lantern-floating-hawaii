import { useEffect, useRef, useSyncExternalStore } from 'react';
import { Link } from 'react-router-dom';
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
    // A hidden tab must not keep the loop running. Resume only when this page is showing
    // and the tab is visible; the listener below handles the change after mount.
    if (active && document.visibilityState === 'visible') resumeRenderer();
    else pauseRenderer();
  }, [active]);

  useEffect(() => {
    // One listener for the stage. Cleanup removes it, including Strict Mode's replay,
    // so listeners do not stack. Resume only while the live page is active: hiding the
    // tab on another page and showing it again must not start the loop.
    const onVisibility = () => {
      if (document.visibilityState === 'hidden') pauseRenderer();
      else if (active) resumeRenderer();
    };
    document.addEventListener('visibilitychange', onVisibility);
    return () => document.removeEventListener('visibilitychange', onVisibility);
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

// Desktop capture, shown only when the live renderer cannot draw. It is not the live render.
// 228c95a is the newest journey capture (web/public/journey/captures.json): reference, frame 240.
function FallbackStill() {
  return (
    <figure className="stage-fallback">
      <img
        src={`${import.meta.env.BASE_URL}journey/228c95a-reference.webp`}
        alt="Still of lanterns floating on the ocean at sunset, the sun on the horizon and an island silhouette to the right. Desktop build, reference camera."
        width={1280}
        height={720}
        decoding="async"
      />
      <figcaption>
        A still rendered by the desktop build at commit 228c95a (2026-12-02), reference camera, frame 240.{' '}
        <Link to="/journey">See how the scene was built</Link>
      </figcaption>
    </figure>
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
          <p>To see it live:</p>
          <ul>
            <li>
              Turn on graphics (hardware) acceleration and restart the browser. Chrome and Edge:
              Settings › System › &ldquo;Use graphics acceleration when available&rdquo;. Firefox:
              Settings › General › Performance.
            </li>
            <li>Update the browser and the graphics driver.</li>
            <li>Or open this page in an up-to-date Chrome, Edge, Firefox or Safari.</li>
          </ul>
          <FallbackStill />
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
          <FallbackStill />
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
          <FallbackStill />
        </div>
      );
  }
}
