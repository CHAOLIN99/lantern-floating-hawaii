import { useEffect } from 'react';
import { Link, useSearchParams } from 'react-router-dom';
import referencesJson from '../content/references.json';
import './references.css';

// HashRouter stores the path in the URL hash, so a "#id" link would leave this page.
// Related-research links use ?research= instead, and the effect below scrolls to the entry.
const RESEARCH_PARAM = 'research';
const FILE_BLOB = 'https://github.com/CHAOLIN99/lantern-floating-hawaii/blob/master/';

const GROUPS = ['Water', 'Lanterns', 'Fire and smoke', 'Light and image'] as const;

type GroupName = (typeof GROUPS)[number];

interface SourceRef {
  file: string;
  heading: string;
}

interface ResearchEntry {
  id: string;
  authors: string;
  title: string;
  venue: string | null;
  year: number | null;
  urls: string[];
  usedFor: string;
  source: SourceRef;
}

interface TechniqueEntry {
  id: string;
  group: GroupName;
  name: string;
  summary: string;
  files: string[];
  relatedResearch: string[];
  source: SourceRef;
}

interface ReferencesContent {
  research: ResearchEntry[];
  techniques: TechniqueEntry[];
}

type Ok<T> = { ok: true; value: T };
type Err = { ok: false; error: string };
type Result<T> = Ok<T> | Err;

function ok<T>(value: T): Ok<T> {
  return { ok: true, value };
}

function err(error: string): Err {
  return { ok: false, error: `references.json: ${error}` };
}

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

function isGroup(value: string): value is GroupName {
  for (const group of GROUPS) {
    if (group === value) return true;
  }
  return false;
}

const ID_RE = /^[a-z0-9]+(?:-[a-z0-9]+)*$/;

function parseString(value: unknown, label: string): Result<string> {
  if (typeof value !== 'string' || value.length === 0) {
    return err(`${label} must be a non-empty string`);
  }
  return ok(value);
}

function parseNullableString(value: unknown, label: string): Result<string | null> {
  if (value === null) return ok(null);
  return parseString(value, label);
}

function parseYear(value: unknown, label: string): Result<number | null> {
  if (value === null) return ok(null);
  if (typeof value !== 'number' || !Number.isInteger(value)) {
    return err(`${label} must be an integer year or null`);
  }
  return ok(value);
}

function parseStrings(value: unknown, label: string, min: number): Result<string[]> {
  if (!Array.isArray(value)) return err(`${label} must be an array`);
  const out: string[] = [];
  let index = 0;
  for (const item of value) {
    if (typeof item !== 'string' || item.length === 0) {
      return err(`${label}[${index}] must be a non-empty string`);
    }
    out.push(item);
    index += 1;
  }
  if (out.length < min) return err(`${label} must not be empty`);
  return ok(out);
}

function parseSource(value: unknown, label: string): Result<SourceRef> {
  if (!isRecord(value)) return err(`${label} must be an object`);
  const file = parseString(value.file, `${label}.file`);
  if (!file.ok) return file;
  const heading = parseString(value.heading, `${label}.heading`);
  if (!heading.ok) return heading;
  return ok({ file: file.value, heading: heading.value });
}

function parseId(value: unknown, label: string): Result<string> {
  const parsed = parseString(value, label);
  if (!parsed.ok) return parsed;
  if (!ID_RE.test(parsed.value)) return err(`${label} must be a lowercase id`);
  return parsed;
}

function parseResearchEntry(value: unknown, index: number): Result<ResearchEntry> {
  const label = `research[${index}]`;
  if (!isRecord(value)) return err(`${label} must be an object`);
  const id = parseId(value.id, `${label}.id`);
  if (!id.ok) return id;
  const authors = parseString(value.authors, `${label}.authors`);
  if (!authors.ok) return authors;
  const title = parseString(value.title, `${label}.title`);
  if (!title.ok) return title;
  const venue = parseNullableString(value.venue, `${label}.venue`);
  if (!venue.ok) return venue;
  const year = parseYear(value.year, `${label}.year`);
  if (!year.ok) return year;
  const urls = parseStrings(value.urls, `${label}.urls`, 1);
  if (!urls.ok) return urls;
  for (let i = 0; i < urls.value.length; i += 1) {
    const url = urls.value[i];
    if (url === undefined || !url.startsWith('https://')) {
      return err(`${label}.urls[${i}] must be an https URL`);
    }
  }
  const usedFor = parseString(value.usedFor, `${label}.usedFor`);
  if (!usedFor.ok) return usedFor;
  const source = parseSource(value.source, `${label}.source`);
  if (!source.ok) return source;
  return ok({
    id: id.value,
    authors: authors.value,
    title: title.value,
    venue: venue.value,
    year: year.value,
    urls: urls.value,
    usedFor: usedFor.value,
    source: source.value,
  });
}

function isRepoPath(path: string): boolean {
  if (path.startsWith('/') || path.includes('\\')) return false;
  for (const part of path.split('/')) {
    if (part === '' || part === '.' || part === '..') return false;
  }
  return true;
}

function parseTechniqueEntry(
  value: unknown,
  index: number,
  researchIds: ReadonlySet<string>,
): Result<TechniqueEntry> {
  const label = `techniques[${index}]`;
  if (!isRecord(value)) return err(`${label} must be an object`);
  const id = parseId(value.id, `${label}.id`);
  if (!id.ok) return id;
  const groupText = parseString(value.group, `${label}.group`);
  if (!groupText.ok) return groupText;
  if (!isGroup(groupText.value)) {
    return err(`${label}.group must be one of: ${GROUPS.join(', ')}`);
  }
  const name = parseString(value.name, `${label}.name`);
  if (!name.ok) return name;
  const summary = parseString(value.summary, `${label}.summary`);
  if (!summary.ok) return summary;
  const files = parseStrings(value.files, `${label}.files`, 1);
  if (!files.ok) return files;
  for (let i = 0; i < files.value.length; i += 1) {
    const path = files.value[i];
    if (path === undefined || !isRepoPath(path)) {
      return err(`${label}.files[${i}] must be a repo-relative path`);
    }
  }
  const related = parseStrings(value.relatedResearch, `${label}.relatedResearch`, 0);
  if (!related.ok) return related;
  for (let i = 0; i < related.value.length; i += 1) {
    const researchId = related.value[i];
    if (researchId === undefined || !researchIds.has(researchId)) {
      return err(`${label}.relatedResearch[${i}] is not a research id`);
    }
  }
  const source = parseSource(value.source, `${label}.source`);
  if (!source.ok) return source;
  return ok({
    id: id.value,
    group: groupText.value,
    name: name.value,
    summary: summary.value,
    files: files.value,
    relatedResearch: related.value,
    source: source.value,
  });
}

function duplicateId(ids: readonly string[]): string | null {
  const seen = new Set<string>();
  for (const id of ids) {
    if (seen.has(id)) return id;
    seen.add(id);
  }
  return null;
}

// The JSON module type is not a runtime check. Build the objects field by field.
function validateReferences(data: unknown): Result<ReferencesContent> {
  if (!isRecord(data)) return err('the root must be an object');
  if (!Array.isArray(data.research) || data.research.length === 0) {
    return err('research must be a non-empty array');
  }
  const research: ResearchEntry[] = [];
  let index = 0;
  for (const item of data.research) {
    const parsed = parseResearchEntry(item, index);
    if (!parsed.ok) return parsed;
    research.push(parsed.value);
    index += 1;
  }
  const repeatedResearch = duplicateId(research.map((entry) => entry.id));
  if (repeatedResearch !== null) return err(`duplicate research id ${repeatedResearch}`);
  const researchIds = new Set(research.map((entry) => entry.id));

  if (!Array.isArray(data.techniques) || data.techniques.length === 0) {
    return err('techniques must be a non-empty array');
  }
  const techniques: TechniqueEntry[] = [];
  index = 0;
  for (const item of data.techniques) {
    const parsed = parseTechniqueEntry(item, index, researchIds);
    if (!parsed.ok) return parsed;
    techniques.push(parsed.value);
    index += 1;
  }
  const repeatedTechnique = duplicateId(techniques.map((entry) => entry.id));
  if (repeatedTechnique !== null) return err(`duplicate technique id ${repeatedTechnique}`);
  return ok({ research, techniques });
}

const content = validateReferences(referencesJson);

function withPeriod(text: string): string {
  return text.endsWith('.') ? text : `${text}.`;
}

function citationLine(entry: ResearchEntry): string | null {
  if (entry.venue !== null && entry.year !== null) return `${entry.venue}, ${entry.year}.`;
  if (entry.venue !== null) return `${entry.venue}.`;
  if (entry.year !== null) return `${entry.year}.`;
  return null;
}

function sourceLine(source: SourceRef): string {
  const join = /^\d/.test(source.heading) ? ' § ' : ', ';
  return `From ${source.file}${join}${source.heading}`;
}

function fileUrl(path: string): string {
  return FILE_BLOB + path.split('/').map(encodeURIComponent).join('/');
}

function groupDomId(group: string): string {
  return `group-${group.toLowerCase().replace(/[^a-z0-9]+/g, '-')}`;
}

function techniquesByGroup(techniques: readonly TechniqueEntry[]): Map<GroupName, TechniqueEntry[]> {
  const grouped = new Map<GroupName, TechniqueEntry[]>();
  for (const group of GROUPS) grouped.set(group, []);
  for (const technique of techniques) {
    const list = grouped.get(technique.group);
    if (list) list.push(technique);
  }
  return grouped;
}

export function References() {
  const [params] = useSearchParams();
  const sourceId = params.get(RESEARCH_PARAM);
  useEffect(() => {
    if (!content.ok || sourceId === null || sourceId.length === 0) return;
    const target = document.getElementById(`research-${sourceId}`);
    if (!(target instanceof HTMLElement)) return;
    target.scrollIntoView({ block: 'start' });
    target.focus();
  }, [sourceId]);

  if (!content.ok) {
    return (
      <article className="references">
        <h1>References</h1>
        <p className="ref-error" role="alert">
          {content.error}
        </p>
      </article>
    );
  }

  const researchById = new Map(content.value.research.map((entry) => [entry.id, entry]));
  const grouped = techniquesByGroup(content.value.techniques);

  return (
    <article className="references">
      <h1>References</h1>
      <p className="ref-intro">
        Research and algorithms behind the renderer, paraphrased from the project notes. Each entry
        names the section it came from.
      </p>

      <section aria-labelledby="research-heading">
        <h2 id="research-heading">Research</h2>
        <p className="ref-section-note">The works listed in the ocean research note&apos;s sources.</p>
        <ol className="research-list">
          {content.value.research.map((entry) => {
            const meta = citationLine(entry);
            const current = sourceId === entry.id;
            return (
              <li
                key={entry.id}
                id={`research-${entry.id}`}
                tabIndex={-1}
                className={current ? 'ref-card is-current' : 'ref-card'}
              >
                <h3>
                  <cite>{entry.title}</cite>
                </h3>
                <p className="ref-authors">{withPeriod(entry.authors)}</p>
                {meta !== null && <p>{meta}</p>}
                <p>{entry.usedFor}</p>
                <ul aria-label="Paper links">
                  {entry.urls.map((url) => (
                    <li key={url}>
                      <a href={url} target="_blank" rel="noreferrer">
                        {url}
                        <span className="ref-sr"> (opens in a new tab)</span>
                      </a>
                    </li>
                  ))}
                </ul>
                <p className="ref-source">{sourceLine(entry.source)}</p>
              </li>
            );
          })}
        </ol>
      </section>

      <section aria-labelledby="techniques-heading">
        <h2 id="techniques-heading">Techniques</h2>
        <p className="ref-section-note">
          Where each technique is implemented. A research link is shown only where the notes connect
          the two.
        </p>
        {GROUPS.map((group) => {
          const items = grouped.get(group);
          if (items === undefined || items.length === 0) return null;
          const headingId = groupDomId(group);
          return (
            <section key={group} className="technique-group" aria-labelledby={headingId}>
              <h3 id={headingId}>{group}</h3>
              <ul className="technique-list">
                {items.map((technique) => (
                  <li key={technique.id} className="ref-card">
                    <h4>{technique.name}</h4>
                    <p>{technique.summary}</p>
                    <ul aria-label="Files">
                      {technique.files.map((path) => (
                        <li key={path}>
                          <a href={fileUrl(path)} target="_blank" rel="noreferrer">
                            <code>{path}</code>
                            <span className="ref-sr"> (opens in a new tab)</span>
                          </a>
                        </li>
                      ))}
                    </ul>
                    {technique.relatedResearch.length > 0 && (
                      <ul aria-label="Related research">
                        {technique.relatedResearch.map((id) => {
                          const related = researchById.get(id);
                          if (related === undefined) return null;
                          return (
                            <li key={id}>
                              <Link to={`/references?${RESEARCH_PARAM}=${id}`}>
                                <cite>{related.title}</cite>
                              </Link>
                            </li>
                          );
                        })}
                      </ul>
                    )}
                    <p className="ref-source">{sourceLine(technique.source)}</p>
                  </li>
                ))}
              </ul>
            </section>
          );
        })}
      </section>
    </article>
  );
}
