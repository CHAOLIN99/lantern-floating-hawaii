// The settings half of the page contract in src/platform/PageHooks.h: reads the renderer's parameter
// schema (src/ui/ParamSchema.cpp, the same table the ImGui panel draws from) and changes parameters
// through it. The JSON from WebAssembly is checked here before it is used, and every value is checked
// against the schema before it is sent; C++ checks it again and refuses anything outside the range.

import { callRenderer } from './renderer';

export const SUPPORTED_SCHEMA_VERSION = 1; // kSchemaVersion in src/ui/ParamSchema.h

export interface ParamSection {
  id: string;
  tab: string;
  label: string;
  defaultOpen: boolean;
}

interface ParamBase {
  id: string;
  section: string;
  group: string;
  label: string;
}

export interface NumberParam extends ParamBase {
  kind: 'float' | 'int' | 'seed';
  min: number;
  max: number;
  decimals: number;
  prefix: string;
  suffix: string;
  logarithmic: boolean;
  default: number;
}

export interface BoolParam extends ParamBase {
  kind: 'bool';
  default: boolean;
}

export type Rgb = readonly [number, number, number];

export interface ColorParam extends ParamBase {
  kind: 'color';
  default: Rgb;
}

export type Param = NumberParam | BoolParam | ColorParam;
export type ParamValue = number | boolean | Rgb;

export interface Schema {
  version: number;
  sections: ParamSection[];
  params: Param[];
  byId: ReadonlyMap<string, Param>;
}

export interface RendererValues {
  params: ReadonlyMap<string, ParamValue>;
  cameraMode: 'orbit' | 'fly';
}

// Camera and lantern commands the renderer accepts (lanterns_action).
export type RendererAction =
  | 'referenceCamera'
  | 'resetOrbitCamera'
  | 'highCamera'
  | 'followLantern'
  | 'toggleCameraMode'
  | 'respawnLanterns';

export type Result = { ok: true } | { ok: false; error: string };

class SchemaError extends Error {}

// --- Runtime checks of the JSON the renderer returns -------------------------------------------

type Json = unknown;

function isObject(v: Json): v is Record<string, Json> {
  return typeof v === 'object' && v !== null && !Array.isArray(v);
}

function str(o: Record<string, Json>, key: string, where: string): string {
  const v = o[key];
  if (typeof v !== 'string') throw new SchemaError(`${where}.${key} is not a string`);
  return v;
}

function num(o: Record<string, Json>, key: string, where: string): number {
  const v = o[key];
  if (typeof v !== 'number' || !Number.isFinite(v)) throw new SchemaError(`${where}.${key} is not a finite number`);
  return v;
}

function bool(o: Record<string, Json>, key: string, where: string): boolean {
  const v = o[key];
  if (typeof v !== 'boolean') throw new SchemaError(`${where}.${key} is not a boolean`);
  return v;
}

function rgb(v: Json, where: string): Rgb {
  if (!Array.isArray(v) || v.length !== 3) throw new SchemaError(`${where} is not an [r, g, b] array`);
  const component = (c: Json): number => {
    if (typeof c !== 'number' || !Number.isFinite(c) || c < 0) throw new SchemaError(`${where} has a bad component`);
    return c;
  };
  return [component(v[0]), component(v[1]), component(v[2])];
}

function parseParam(v: Json, sections: ReadonlySet<string>, i: number): Param {
  const where = `params[${i}]`;
  if (!isObject(v)) throw new SchemaError(`${where} is not an object`);
  const base: ParamBase = {
    id: str(v, 'id', where),
    section: str(v, 'section', where),
    group: str(v, 'group', where),
    label: str(v, 'label', where),
  };
  if (!sections.has(base.section)) throw new SchemaError(`${where} (${base.id}) names unknown section ${base.section}`);
  const kind = str(v, 'kind', where);
  switch (kind) {
    case 'float':
    case 'int':
    case 'seed': {
      const p: NumberParam = {
        ...base,
        kind,
        min: num(v, 'min', where),
        max: num(v, 'max', where),
        decimals: num(v, 'decimals', where),
        prefix: str(v, 'prefix', where),
        suffix: str(v, 'suffix', where),
        logarithmic: bool(v, 'logarithmic', where),
        default: num(v, 'default', where),
      };
      if (!(p.min < p.max)) throw new SchemaError(`${base.id}: min is not below max`);
      if (!Number.isInteger(p.decimals) || p.decimals < 0 || p.decimals > 10) {
        throw new SchemaError(`${base.id}: bad decimals`);
      }
      return p;
    }
    case 'bool':
      return { ...base, kind, default: bool(v, 'default', where) };
    case 'color':
      return { ...base, kind, default: rgb(v.default, `${base.id}.default`) };
    default:
      throw new SchemaError(`${base.id}: unknown kind ${kind}`);
  }
}

function parseSchema(text: string): Schema {
  const v: Json = JSON.parse(text);
  if (!isObject(v)) throw new SchemaError('the schema is not an object');
  const version = num(v, 'version', 'schema');
  if (version !== SUPPORTED_SCHEMA_VERSION) {
    throw new SchemaError(`schema version ${version}; this page understands version ${SUPPORTED_SCHEMA_VERSION}`);
  }
  if (!Array.isArray(v.sections) || !Array.isArray(v.params)) throw new SchemaError('schema lists are missing');
  const sections = v.sections.map((s: Json, i: number): ParamSection => {
    const where = `sections[${i}]`;
    if (!isObject(s)) throw new SchemaError(`${where} is not an object`);
    return {
      id: str(s, 'id', where),
      tab: str(s, 'tab', where),
      label: str(s, 'label', where),
      defaultOpen: bool(s, 'defaultOpen', where),
    };
  });
  const sectionIds = new Set(sections.map((s) => s.id));
  const params = v.params.map((p: Json, i: number) => parseParam(p, sectionIds, i));
  const byId = new Map(params.map((p) => [p.id, p]));
  if (byId.size !== params.length) throw new SchemaError('duplicate parameter ids');
  return { version, sections, params, byId };
}

function parseValues(text: string, schema: Schema): RendererValues {
  const v: Json = JSON.parse(text);
  if (!isObject(v) || !isObject(v.params)) throw new SchemaError('the values are not an object');
  const mode = v.cameraMode;
  if (mode !== 'orbit' && mode !== 'fly') throw new SchemaError('unknown camera mode');
  const values = new Map<string, ParamValue>();
  for (const p of schema.params) {
    const raw = v.params[p.id];
    if (p.kind === 'color') values.set(p.id, rgb(raw, p.id));
    else if (p.kind === 'bool') {
      if (typeof raw !== 'boolean') throw new SchemaError(`${p.id} is not a boolean`);
      values.set(p.id, raw);
    } else {
      if (typeof raw !== 'number' || !Number.isFinite(raw)) throw new SchemaError(`${p.id} is not a number`);
      values.set(p.id, raw);
    }
  }
  return { params: values, cameraMode: mode };
}

// --- Bridge calls -------------------------------------------------------------------------------

let schema: Schema | null = null;

// The schema, read from the renderer once it is running. Throws if the renderer's answer is malformed
// or from an unsupported schema version.
export function loadSchema(): Schema {
  if (!schema) schema = parseSchema(callRenderer('lanterns_get_schema', 'string', [], []));
  return schema;
}

export function readValues(s: Schema): RendererValues {
  return parseValues(callRenderer('lanterns_get_values', 'string', [], []), s);
}

// Status codes from PageHooks.h.
function statusResult(code: number, what: string): Result {
  switch (code) {
    case 0:
      return { ok: true };
    case 1:
      return { ok: false, error: `The renderer does not know ${what}.` };
    case 2:
      return { ok: false, error: `${what} is a different kind of value.` };
    default:
      return { ok: false, error: `The renderer refused the value for ${what}.` };
  }
}

// A float32 value without its binary noise (0.35f arrives as 0.349999994); whole numbers exactly.
export function shortNumber(v: number): string {
  return Number.isInteger(v) ? String(v) : String(Number(v.toPrecision(7)));
}

// Why `value` is not acceptable for `p`, or null. Outside the declared range is refused, not
// clamped, matching ui::setNumber. An in-range value that breaks an ordering rule is still sent;
// C++ then moves the dependent field, and the panel reads the values back.
export function numberProblem(p: NumberParam, value: number): string | null {
  if (!Number.isFinite(value)) return 'Enter a number.';
  if (p.kind !== 'float' && !Number.isInteger(value)) return 'Enter a whole number.';
  if (value < p.min || value > p.max) return `Enter a value from ${shortNumber(p.min)} to ${shortNumber(p.max)}.`;
  return null;
}

// loadSchema and readValues still throw; their caller already catches. A write that finds the
// renderer gone returns the failure instead, so a click cannot become an uncaught exception.
function callStatus(what: string, call: () => number): Result {
  try {
    return statusResult(call(), what);
  } catch (e) {
    return { ok: false, error: e instanceof Error ? e.message : String(e) };
  }
}

export function setNumber(p: NumberParam, value: number): Result {
  const problem = numberProblem(p, value);
  if (problem) return { ok: false, error: problem };
  return callStatus(p.id, () => callRenderer('lanterns_set_number', 'number', ['string', 'number'], [p.id, value]));
}

export function setBool(p: BoolParam, value: boolean): Result {
  return callStatus(p.id, () => callRenderer('lanterns_set_number', 'number', ['string', 'number'], [p.id, value ? 1 : 0]));
}

export function setColor(p: ColorParam, value: Rgb): Result {
  if (value.some((c) => !Number.isFinite(c) || c < 0)) return { ok: false, error: 'Each component must be 0 or more.' };
  return callStatus(p.id, () =>
    callRenderer('lanterns_set_color', 'number', ['string', 'number', 'number', 'number'], [p.id, ...value]),
  );
}

export function resetSection(section: ParamSection): Result {
  return callStatus(section.id, () => callRenderer('lanterns_reset_section', 'number', ['string'], [section.id]));
}

export function runAction(action: RendererAction): Result {
  return callStatus(action, () => callRenderer('lanterns_action', 'number', ['string'], [action]));
}
