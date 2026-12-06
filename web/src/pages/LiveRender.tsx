// Text shown beside the canvas on the live-render page (the canvas itself is the persistent
// RendererStage). The controls listed are the renderer's own (README "Controls").
export function LiveRenderNotes() {
  return (
    <aside className="live-notes" aria-label="How to use the live render">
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
        <dt>Settings (F1)</dt>
        <dd>every renderer setting</dd>
        <dt>Tab</dt>
        <dd>leave the scene</dd>
      </dl>
    </aside>
  );
}
