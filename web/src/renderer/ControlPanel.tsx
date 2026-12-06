import { useCallback, useEffect, useId, useMemo, useState, useSyncExternalStore, type ReactNode } from 'react';
import { getState, rendererAcceptsCalls, subscribe } from './renderer';
import {
  loadSchema,
  numberProblem,
  readValues,
  resetSection,
  runAction,
  setBool,
  setColor,
  setNumber,
  shortNumber,
  type BoolParam,
  type ColorParam,
  type NumberParam,
  type Param,
  type ParamSection,
  type RendererAction,
  type RendererValues,
  type Result,
  type Rgb,
  type Schema,
} from './params';

// How often the panel re-reads the renderer's values, so changes made with the keyboard or mouse in
// the scene (Space pauses, the scroll wheel sets the fly speed, presets set the field of view) show.
const POLL_MS = 250;

// The renderer's toolbar switches (DebugUI::drawToolbar), by schema id.
const SHOW_TOGGLES: readonly { id: string; label: string }[] = [
  { id: 'flow.showArrows', label: 'Flow arrows' },
  { id: 'flow.showTrails', label: 'Trails' },
  { id: 'lanternPhysics.showCollisionCircles', label: 'Collisions' },
  { id: 'rendering.wireframeWater', label: 'Wireframe' },
  { id: 'rendering.showGrid', label: 'Grid' },
  { id: 'reflection.enabled', label: 'Reflection' },
  { id: 'fire.enabled', label: 'Fire' },
  { id: 'smoke.enabled', label: 'Smoke' },
];

const CAMERA_PRESETS: readonly { action: RendererAction; label: string }[] = [
  { action: 'referenceCamera', label: 'Reference' },
  { action: 'resetOrbitCamera', label: 'Orbit' },
  { action: 'highCamera', label: 'High' },
  { action: 'followLantern', label: 'Follow' },
];

type Loaded =
  | { kind: 'waiting' }
  | { kind: 'failed'; message: string }
  | { kind: 'ready'; schema: Schema; values: RendererValues };

function describe(e: unknown): string {
  return e instanceof Error ? e.message : String(e);
}

// Reads the schema once the renderer runs, then keeps the values fresh while it runs. When it
// leaves running/paused, the controls go back to waiting so they do not call a stopped renderer.
function useRendererSettings() {
  const rendererState = useSyncExternalStore(subscribe, getState);
  const [loaded, setLoaded] = useState<Loaded>({ kind: 'waiting' });
  const accepts = rendererState.kind === 'running' || rendererState.kind === 'paused';

  const refresh = useCallback(() => {
    if (!rendererAcceptsCalls()) return;
    try {
      const schema = loadSchema();
      setLoaded({ kind: 'ready', schema, values: readValues(schema) });
    } catch (e) {
      setLoaded({ kind: 'failed', message: describe(e) });
    }
  }, []);

  useEffect(() => {
    if (!accepts) {
      setLoaded((current) => (current.kind === 'waiting' ? current : { kind: 'waiting' }));
      return;
    }
    refresh();
    if (rendererState.kind !== 'running') return; // a paused main loop changes nothing
    const timer = window.setInterval(() => {
      if (document.visibilityState === 'visible') refresh();
    }, POLL_MS);
    return () => window.clearInterval(timer);
  }, [accepts, rendererState.kind, refresh]);

  return { loaded, refresh, rendererState };
}

export function ControlPanel() {
  const { loaded, refresh, rendererState } = useRendererSettings();
  const [error, setError] = useState<string | null>(null);

  // Every change goes through here: show a refusal, then re-read what the renderer now holds.
  const apply = useCallback(
    (result: Result) => {
      setError(result.ok ? null : result.error);
      refresh();
    },
    [refresh],
  );

  if (loaded.kind === 'failed') {
    return (
      <section className="panel-message" role="alert">
        <h2>Settings unavailable</h2>
        <p>The renderer's parameter list could not be read: {loaded.message}</p>
      </section>
    );
  }
  if (loaded.kind === 'waiting') {
    return (
      <p className="panel-message" role="status">
        {rendererState.kind === 'loading' || rendererState.kind === 'idle'
          ? 'The settings appear once the renderer is running.'
          : 'The renderer is not running, so its settings cannot be changed.'}
      </p>
    );
  }
  return (
    <div className="control-panel">
      {error && (
        <p className="panel-error" role="alert">
          {error}
        </p>
      )}
      <QuickBar schema={loaded.schema} values={loaded.values} apply={apply} />
      <SettingsTabs schema={loaded.schema} values={loaded.values} apply={apply} />
    </div>
  );
}

interface PanelProps {
  schema: Schema;
  values: RendererValues;
  apply: (result: Result) => void;
}

// The renderer's toolbar: camera presets, camera mode, pause, respawn and the view switches.
function QuickBar({ schema, values, apply }: PanelProps) {
  const paused = schema.byId.get('scene.paused');
  const toggles = SHOW_TOGGLES.map((t) => ({ ...t, param: schema.byId.get(t.id) }));
  const missing = toggles.filter((t) => t.param?.kind !== 'bool').map((t) => t.id);
  if (paused?.kind !== 'bool') missing.push('scene.paused');

  return (
    <section className="quick-bar" aria-label="View">
      {missing.length > 0 && (
        <p className="panel-error" role="alert">
          The renderer has no switch named {missing.join(', ')}.
        </p>
      )}
      <div className="button-row" role="group" aria-label="Camera">
        <span className="row-label">Camera</span>
        {CAMERA_PRESETS.map((p) => (
          <button key={p.action} type="button" onClick={() => apply(runAction(p.action))}>
            {p.label}
          </button>
        ))}
      </div>
      <div className="button-row" role="group" aria-label="Camera mode">
        <span className="row-label">Mode</span>
        {(['orbit', 'fly'] as const).map((mode) => (
          <button
            key={mode}
            type="button"
            aria-pressed={values.cameraMode === mode}
            onClick={() => {
              if (values.cameraMode !== mode) apply(runAction('toggleCameraMode'));
            }}
          >
            {mode === 'orbit' ? 'Orbit' : 'Fly'}
          </button>
        ))}
        {paused?.kind === 'bool' && (
          <button
            type="button"
            aria-pressed={values.params.get(paused.id) === true}
            onClick={() => apply(setBool(paused, values.params.get(paused.id) !== true))}
          >
            Paused
          </button>
        )}
        <button type="button" onClick={() => apply(runAction('respawnLanterns'))}>
          Respawn all
        </button>
      </div>
      <div className="button-row" role="group" aria-label="Show">
        <span className="row-label">Show</span>
        {toggles.map(({ id, label, param }) =>
          param?.kind === 'bool' ? (
            <button
              key={id}
              type="button"
              aria-pressed={values.params.get(id) === true}
              onClick={() => apply(setBool(param, values.params.get(id) !== true))}
            >
              {label}
            </button>
          ) : null,
        )}
      </div>
    </section>
  );
}

// Tabs and sections in the order of the ImGui panel.
function SettingsTabs({ schema, values, apply }: PanelProps) {
  const tabs = useMemo(() => [...new Set(schema.sections.map((s) => s.tab))], [schema]);
  const [tab, setTab] = useState(tabs[0] ?? '');
  const panelId = useId();

  return (
    <section className="settings" aria-label="Settings">
      <div className="button-row tab-row" role="group" aria-label="Settings group">
        {tabs.map((t) => (
          <button key={t} type="button" aria-pressed={t === tab} aria-controls={panelId} onClick={() => setTab(t)}>
            {t}
          </button>
        ))}
      </div>
      <div id={panelId}>
        {schema.sections
          .filter((s) => s.tab === tab)
          .map((s) => (
            <Section
              key={s.id}
              section={s}
              params={schema.params.filter((p) => p.section === s.id)}
              values={values}
              apply={apply}
            />
          ))}
      </div>
    </section>
  );
}

function Section({
  section,
  params,
  values,
  apply,
}: {
  section: ParamSection;
  params: Param[];
  values: RendererValues;
  apply: (result: Result) => void;
}) {
  const [open, setOpen] = useState(section.defaultOpen);
  const bodyId = useId();

  // Runs of parameters with the same group, as the ImGui separators and tree nodes show them. A
  // named group is a labelled group, so two "Fade start" fields in one section stay distinguishable.
  const groups: { name: string; params: Param[] }[] = [];
  for (const p of params) {
    const last = groups[groups.length - 1];
    if (last && last.name === p.group) last.params.push(p);
    else groups.push({ name: p.group, params: [p] });
  }
  const rows: ReactNode[] = groups.map((g, i) => {
    const controls = g.params.map((p) => <Control key={p.id} param={p} values={values} apply={apply} />);
    if (!g.name) return <div key={`run-${i}`}>{controls}</div>;
    const headingId = `${bodyId}-group-${i}`;
    return (
      <div key={`run-${i}`} role="group" aria-labelledby={headingId}>
        <h4 id={headingId}>{g.name}</h4>
        {controls}
      </div>
    );
  });

  return (
    <section className="param-section">
      <div className="section-header">
        <h3>
          <button type="button" aria-expanded={open} aria-controls={bodyId} onClick={() => setOpen(!open)}>
            <span aria-hidden="true">{open ? '▾' : '▸'}</span> {section.label}
          </button>
        </h3>
        <button
          type="button"
          className="quiet"
          aria-label={`Reset ${section.label} to defaults`}
          onClick={() => apply(resetSection(section))}
        >
          Reset
        </button>
      </div>
      {open && (
        <div id={bodyId} className="section-body">
          {rows}
        </div>
      )}
    </section>
  );
}

function Control({ param, values, apply }: { param: Param; values: RendererValues; apply: (r: Result) => void }) {
  const value = values.params.get(param.id);
  switch (param.kind) {
    case 'bool':
      return typeof value === 'boolean' ? <BoolControl param={param} value={value} apply={apply} /> : null;
    case 'color':
      return typeof value === 'object' ? <ColorControl param={param} value={value} apply={apply} /> : null;
    default:
      return typeof value === 'number' ? <NumberControl param={param} value={value} apply={apply} /> : null;
  }
}

function BoolControl({ param, value, apply }: { param: BoolParam; value: boolean; apply: (r: Result) => void }) {
  return (
    <label className="param param-bool">
      <input type="checkbox" checked={value} onChange={(e) => apply(setBool(param, e.target.checked))} />
      {param.label}
    </label>
  );
}

// Slider positions for logarithmic parameters (ImGuiSliderFlags_Logarithmic), 0..LOG_STEPS.
const LOG_STEPS = 1000;

function logFloor(p: NumberParam): number {
  // Where the logarithmic scale starts when the range starts at 0 (ImGui does the same with a
  // small epsilon): one step of the displayed precision.
  return p.min > 0 ? p.min : Math.min(10 ** -Math.max(p.decimals, 1), p.max / 10);
}

function toPosition(p: NumberParam, v: number): number {
  if (!p.logarithmic) return v;
  const lo = logFloor(p);
  if (v <= lo) return 0;
  return Math.round((Math.log(v / lo) / Math.log(p.max / lo)) * LOG_STEPS);
}

function fromPosition(p: NumberParam, position: number): number {
  if (!p.logarithmic) return position;
  if (position <= 0) return p.min;
  return logFloor(p) * (p.max / logFloor(p)) ** (position / LOG_STEPS);
}

// Rounds a linear value to the displayed precision, unless that would leave the range.
// Logarithmic sliders skip this: one position step near the minimum is smaller than that precision,
// so rounding would pin the thumb at the low end. fromPosition already stays inside [min, max].
function roundForDisplay(p: NumberParam, v: number): number {
  if (p.kind !== 'float') return Math.round(v);
  const scale = 10 ** p.decimals;
  const rounded = Math.round(v * scale) / scale;
  return rounded >= p.min && rounded <= p.max ? rounded : v;
}

function valueFromSlider(p: NumberParam, position: number): number {
  const v = fromPosition(p, position);
  return p.logarithmic ? v : roundForDisplay(p, v);
}

function NumberControl({ param, value, apply }: { param: NumberParam; value: number; apply: (r: Result) => void }) {
  const id = useId();
  const [draft, setDraft] = useState<string | null>(null); // text being typed, until committed
  const problem = draft === null ? null : numberProblem(param, Number(draft === '' ? NaN : draft));
  const shown = `${param.prefix}${value.toFixed(param.kind === 'float' ? param.decimals : 0)}${param.suffix}`;
  const commit = () => {
    if (draft === null) return;
    if (problem === null) {
      apply(setNumber(param, Number(draft)));
      setDraft(null);
    }
  };

  return (
    <div className="param param-number">
      <label htmlFor={`${id}-slider`}>{param.label}</label>
      <output htmlFor={`${id}-slider`}>{shown}</output>
      {param.kind !== 'seed' && (
        <input
          id={`${id}-slider`}
          type="range"
          min={param.logarithmic ? 0 : param.min}
          max={param.logarithmic ? LOG_STEPS : param.max}
          step={param.logarithmic ? 1 : param.kind === 'int' ? 1 : 10 ** -param.decimals}
          value={toPosition(param, value)}
          aria-valuetext={shown}
          onChange={(e) => apply(setNumber(param, valueFromSlider(param, Number(e.target.value))))}
        />
      )}
      <input
        id={param.kind === 'seed' ? `${id}-slider` : undefined}
        className="exact"
        type="number"
        inputMode={param.kind === 'float' ? 'decimal' : 'numeric'}
        min={param.min}
        max={param.max}
        step={param.kind === 'float' ? 10 ** -param.decimals : 1}
        aria-label={`${param.label}, exact value`}
        aria-invalid={problem !== null}
        aria-describedby={problem ? `${id}-problem` : undefined}
        value={draft ?? shortNumber(value)}
        onChange={(e) => setDraft(e.target.value)}
        onBlur={() => {
          commit();
          if (problem !== null) setDraft(null); // leaving the field drops a value the renderer would refuse
        }}
        onKeyDown={(e) => {
          if (e.key === 'Enter') commit();
          if (e.key === 'Escape') setDraft(null);
        }}
      />
      {problem && (
        <p id={`${id}-problem`} className="field-problem">
          {problem}
        </p>
      )}
    </div>
  );
}

// Linear HDR color as three numbers; the swatch shows it as the screen would before tone mapping.
function ColorControl({ param, value, apply }: { param: ColorParam; value: Rgb; apply: (r: Result) => void }) {
  const id = useId();
  const swatch = value.map((c) => Math.round(255 * linearToSrgb(Math.min(c, 1))));
  const names = ['red', 'green', 'blue'] as const;
  return (
    <fieldset className="param param-color">
      <legend>{param.label}</legend>
      <span
        className="swatch"
        aria-hidden="true"
        style={{ backgroundColor: `rgb(${swatch[0]}, ${swatch[1]}, ${swatch[2]})` }}
      />
      {names.map((name, i) => (
        <ColorComponent
          key={name}
          id={`${id}-${name}`}
          label={`${param.label}, ${name}`}
          value={value[i] ?? 0}
          onCommit={(c) => {
            const next: [number, number, number] = [value[0], value[1], value[2]];
            next[i] = c;
            apply(setColor(param, next));
          }}
        />
      ))}
    </fieldset>
  );
}

function ColorComponent({
  id,
  label,
  value,
  onCommit,
}: {
  id: string;
  label: string;
  value: number;
  onCommit: (v: number) => void;
}) {
  const [draft, setDraft] = useState<string | null>(null);
  const parsed = draft === null || draft === '' ? NaN : Number(draft);
  const bad = draft !== null && !(Number.isFinite(parsed) && parsed >= 0);
  const commit = () => {
    if (draft === null || bad) return;
    onCommit(parsed);
    setDraft(null);
  };
  return (
    <input
      id={id}
      type="number"
      min={0}
      step={0.01}
      inputMode="decimal"
      aria-label={label}
      aria-invalid={bad}
      value={draft ?? shortNumber(value)}
      onChange={(e) => setDraft(e.target.value)}
      onBlur={() => {
        commit();
        if (bad) setDraft(null);
      }}
      onKeyDown={(e) => {
        if (e.key === 'Enter') commit();
        if (e.key === 'Escape') setDraft(null);
      }}
    />
  );
}

function linearToSrgb(c: number): number {
  return c <= 0.0031308 ? 12.92 * c : 1.055 * c ** (1 / 2.4) - 0.055;
}

