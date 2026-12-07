import { ControlPanel } from '../renderer/ControlPanel';

// The column beside the canvas on the live-render page (the canvas itself is the persistent
// RendererStage): the renderer's settings, and how to drive the scene. The controls listed are the
// renderer's own (README "Using the live render").
export function LiveRenderPanel() {
  return (
    <aside className="live-panel" aria-label="Live render settings">
      <ControlPanel />
      <details className="live-notes">
        <summary>Mouse and keyboard</summary>
        <p>
          This is the C++ renderer itself, compiled to WebAssembly and drawn with WebGL 2. Click the
          scene, then:
        </p>
        <dl>
          <dt>Right drag</dt>
          <dd>orbit or look around</dd>
          <dt>Scroll</dt>
          <dd>zoom, or fly speed</dd>
          <dt>Left click on water</dt>
          <dd>drop a ripple</dd>
          <dt>W A S D, Q E</dt>
          <dd>fly (fly camera)</dd>
          <dt>Space</dt>
          <dd>pause the simulation</dd>
          <dt>1</dt>
          <dd>reference camera</dd>
          <dt>F1</dt>
          <dd>the renderer's own panel, with its readouts and checks</dd>
          <dt>Tab</dt>
          <dd>leave the scene</dd>
        </dl>
      </details>
    </aside>
  );
}
