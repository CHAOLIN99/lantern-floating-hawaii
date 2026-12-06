// Runtime checks for journey.json and captures.json. The TypeScript types are not
// a check of the file the page fetches.

export interface NotesSource {
  kind: 'notes';
  heading: string;
}

export interface CommitSource {
  kind: 'commit';
  hash: string;
}

export type ChapterSource = NotesSource | CommitSource;

export interface Chapter {
  id: string;
  title: string;
  date: string;
  before: string;
  after: string;
  sources: ChapterSource[];
  problem?: string;
  changes: string[];
  result?: string;
}

export interface CaptureStill {
  hash: string;
  shortHash: string;
  date: string;
  view: string;
  flags: string[];
  defaults: string;
  pngMd5: string;
  webpFile: string;
  webpMd5: string;
  width: number;
  height: number;
}

export interface CapturesFile {
  schemaVersion: 1;
  generatedAt: string;
  tools: { cmake: string; clang: string; cwebp: string; ffmpeg: string };
  settings: { window: string; frames: number; quality: number };
  captures: CaptureStill[];
}

export type ParseResult<T> = { ok: true; value: T } | { ok: false; error: string };

function fail<T>(error: string): ParseResult<T> {
  return { ok: false, error };
}

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

function requiredString(obj: Record<string, unknown>, key: string): string | null {
  const value = obj[key];
  return typeof value === 'string' && value.length > 0 ? value : null;
}

function optionalString(obj: Record<string, unknown>, key: string): string | null | undefined {
  if (!(key in obj)) return undefined;
  const value = obj[key];
  if (typeof value !== 'string' || value.length === 0) return null;
  return value;
}

const HASH = /^[0-9a-f]{7,40}$/;
const DATE = /^\d{4}-\d{2}-\d{2}$/;
const WEBP_FILE = /^[0-9a-f]{7,40}-[a-z0-9]+\.webp$/;

function parseSource(value: unknown): ChapterSource | null {
  if (!isRecord(value)) return null;
  if (value.kind === 'notes') {
    const heading = requiredString(value, 'heading');
    return heading ? { kind: 'notes', heading } : null;
  }
  if (value.kind === 'commit') {
    const hash = requiredString(value, 'hash');
    if (!hash || !HASH.test(hash)) return null;
    return { kind: 'commit', hash };
  }
  return null;
}

export function parseJourney(data: unknown): ParseResult<Chapter[]> {
  if (!Array.isArray(data) || data.length === 0) {
    return fail('journey.json must be a non-empty list of chapters.');
  }
  const chapters: Chapter[] = [];
  const ids = new Set<string>();
  for (let i = 0; i < data.length; i += 1) {
    const item = data[i];
    const where = `chapter ${i + 1}`;
    if (!isRecord(item)) return fail(`${where} is not an object.`);
    const id = requiredString(item, 'id');
    const title = requiredString(item, 'title');
    const date = requiredString(item, 'date');
    const before = requiredString(item, 'before');
    const after = requiredString(item, 'after');
    if (!id || !/^[a-z0-9-]+$/.test(id)) return fail(`${where} has a bad id.`);
    if (ids.has(id)) return fail(`Duplicate chapter id ${id}.`);
    ids.add(id);
    if (!title) return fail(`${where} has no title.`);
    if (!date || !DATE.test(date)) return fail(`${where} has a bad date.`);
    if (!before || !HASH.test(before) || !after || !HASH.test(after)) {
      return fail(`${where} has a bad before or after hash.`);
    }
    if (!Array.isArray(item.sources) || item.sources.length === 0) {
      return fail(`${where} has no sources.`);
    }
    const sources: ChapterSource[] = [];
    for (const source of item.sources) {
      const parsed = parseSource(source);
      if (!parsed) return fail(`${where} has a source that is not a notes heading or a commit hash.`);
      sources.push(parsed);
    }
    const problem = optionalString(item, 'problem');
    if (problem === null) return fail(`${where} has a problem that is not text.`);
    const result = optionalString(item, 'result');
    if (result === null) return fail(`${where} has a result that is not text.`);
    if (!Array.isArray(item.changes) || item.changes.length < 2 || item.changes.length > 5) {
      return fail(`${where} needs 2 to 5 changes.`);
    }
    const changes: string[] = [];
    for (const change of item.changes) {
      if (typeof change !== 'string' || change.length === 0) {
        return fail(`${where} has a change that is not text.`);
      }
      changes.push(change);
    }
    const chapter: Chapter = { id, title, date, before, after, sources, changes };
    if (problem !== undefined) chapter.problem = problem;
    if (result !== undefined) chapter.result = result;
    chapters.push(chapter);
  }
  return { ok: true, value: chapters };
}

function parseStill(value: unknown, index: number): CaptureStill | string {
  const where = `captures[${index}]`;
  if (!isRecord(value)) return `${where} is not an object.`;
  const hash = requiredString(value, 'hash');
  const shortHash = requiredString(value, 'shortHash');
  const date = requiredString(value, 'date');
  const view = requiredString(value, 'view');
  const defaults = requiredString(value, 'defaults');
  const pngMd5 = requiredString(value, 'pngMd5');
  const webpFile = requiredString(value, 'webpFile');
  const webpMd5 = requiredString(value, 'webpMd5');
  const width = value.width;
  const height = value.height;
  if (!hash || !/^([0-9a-f]{40})$/.test(hash)) return `${where} has a bad hash.`;
  if (!shortHash || !HASH.test(shortHash) || !hash.startsWith(shortHash)) {
    return `${where} short hash does not match its commit.`;
  }
  if (!date || !DATE.test(date)) return `${where} has a bad date.`;
  if (!view || !/^[a-z0-9]+$/.test(view)) return `${where} has a bad view.`;
  if (!Array.isArray(value.flags) || value.flags.length === 0) return `${where} has no flags.`;
  const flags: string[] = [];
  for (const flag of value.flags) {
    if (typeof flag !== 'string' || flag.length === 0) return `${where} has a bad flag.`;
    flags.push(flag);
  }
  if (!defaults) return `${where} has no defaults note.`;
  if (!pngMd5 || !/^[0-9a-f]{32}$/.test(pngMd5)) return `${where} has a bad png md5.`;
  if (!webpMd5 || !/^[0-9a-f]{32}$/.test(webpMd5)) return `${where} has a bad webp md5.`;
  if (!webpFile || !WEBP_FILE.test(webpFile) || !webpFile.startsWith(`${shortHash}-`)) {
    return `${where} has a bad webp file name.`;
  }
  if (typeof width !== 'number' || !Number.isInteger(width) || width <= 0) return `${where} has a bad width.`;
  if (typeof height !== 'number' || !Number.isInteger(height) || height <= 0) {
    return `${where} has a bad height.`;
  }
  return { hash, shortHash, date, view, flags, defaults, pngMd5, webpFile, webpMd5, width, height };
}

function parseTools(value: unknown): CapturesFile['tools'] | null {
  if (!isRecord(value)) return null;
  const cmake = requiredString(value, 'cmake');
  const clang = requiredString(value, 'clang');
  const cwebp = requiredString(value, 'cwebp');
  const ffmpeg = requiredString(value, 'ffmpeg');
  if (!cmake || !clang || !cwebp || !ffmpeg) return null;
  return { cmake, clang, cwebp, ffmpeg };
}

export function parseCaptures(data: unknown): ParseResult<CapturesFile> {
  if (!isRecord(data)) return fail('captures.json is not an object.');
  if (data.schemaVersion !== 1) {
    return fail(`captures.json schemaVersion is ${String(data.schemaVersion)}, expected 1.`);
  }
  const generatedAt = requiredString(data, 'generatedAt');
  if (!generatedAt) return fail('captures.json has no generatedAt.');
  const tools = parseTools(data.tools);
  if (!tools) return fail('captures.json is missing tool versions.');
  if (!isRecord(data.settings)) return fail('captures.json has no settings.');
  const windowSize = requiredString(data.settings, 'window');
  const frames = data.settings.frames;
  const quality = data.settings.quality;
  if (!windowSize) return fail('captures.json has no window setting.');
  if (typeof frames !== 'number' || !Number.isInteger(frames) || frames <= 0) {
    return fail('captures.json has a bad frames setting.');
  }
  if (typeof quality !== 'number' || !Number.isInteger(quality) || quality <= 0) {
    return fail('captures.json has a bad quality setting.');
  }
  if (!Array.isArray(data.captures) || data.captures.length === 0) {
    return fail('captures.json has no captures.');
  }
  const captures: CaptureStill[] = [];
  const seen = new Set<string>();
  for (let i = 0; i < data.captures.length; i += 1) {
    const parsed = parseStill(data.captures[i], i);
    if (typeof parsed === 'string') return fail(parsed);
    const key = `${parsed.shortHash}:${parsed.view}`;
    if (seen.has(key)) return fail(`captures.json lists ${parsed.shortHash} ${parsed.view} twice.`);
    seen.add(key);
    captures.push(parsed);
  }
  return {
    ok: true,
    value: { schemaVersion: 1, generatedAt, tools, settings: { window: windowSize, frames, quality }, captures },
  };
}
