import { useEffect, useState } from 'react';
import journeyData from '../content/journey.json';
import { Compare, type ComparePair } from '../journey/Compare';
import {
  parseCaptures,
  parseJourney,
  type CaptureStill,
  type CapturesFile,
  type Chapter,
} from '../journey/captures';
import './journey.css';

type LoadState =
  | { kind: 'loading' }
  | { kind: 'error'; message: string }
  | { kind: 'ready'; file: CapturesFile };

const VIEW_ORDER = ['reference', 'lantern', 'high'];

function useCaptures(): LoadState {
  const [state, setState] = useState<LoadState>({ kind: 'loading' });
  useEffect(() => {
    const url = `${import.meta.env.BASE_URL}journey/captures.json`;
    const ac = new AbortController();
    fetch(url, { signal: ac.signal })
      .then(async (response) => {
        if (!response.ok) {
          throw new Error(`Could not load the capture list (${response.status} ${response.statusText}).`);
        }
        const data: unknown = await response.json();
        const parsed = parseCaptures(data);
        if (!parsed.ok) throw new Error(parsed.error);
        if (!ac.signal.aborted) setState({ kind: 'ready', file: parsed.value });
      })
      .catch((err: unknown) => {
        if (ac.signal.aborted) return;
        const message = err instanceof Error ? err.message : 'Could not load the capture list.';
        setState({ kind: 'error', message });
      });
    return () => ac.abort();
  }, []);
  return state;
}

function pairsFor(
  captures: readonly CaptureStill[],
  before: string,
  after: string,
): { ok: true; pairs: ComparePair[] } | { ok: false; error: string } {
  const views = new Set<string>();
  for (const still of captures) {
    if (still.shortHash === before || still.shortHash === after) views.add(still.view);
  }
  const ordered = [...views].sort((a, b) => {
    const ia = VIEW_ORDER.indexOf(a);
    const ib = VIEW_ORDER.indexOf(b);
    const ra = ia === -1 ? 99 : ia;
    const rb = ib === -1 ? 99 : ib;
    return ra - rb || a.localeCompare(b);
  });
  const pairs: ComparePair[] = [];
  for (const view of ordered) {
    const beforeStill = captures.find((still) => still.shortHash === before && still.view === view);
    const afterStill = captures.find((still) => still.shortHash === after && still.view === view);
    if (!beforeStill || !afterStill) continue;
    if (beforeStill.width !== afterStill.width || beforeStill.height !== afterStill.height) {
      return {
        ok: false,
        error: `The ${view} captures for ${before} and ${after} are not the same size.`,
      };
    }
    pairs.push({ view, before: beforeStill, after: afterStill });
  }
  if (!pairs.some((pair) => pair.view === 'reference')) {
    return { ok: false, error: `Missing the reference capture for ${before} or ${after}.` };
  }
  return { ok: true, pairs };
}

function ChapterBlock({
  chapter,
  captures,
  frames,
  eager,
}: {
  chapter: Chapter;
  captures: readonly CaptureStill[];
  frames: number;
  eager: boolean;
}) {
  const pairs = pairsFor(captures, chapter.before, chapter.after);
  return (
    <section className="journey-chapter" aria-labelledby={`chapter-${chapter.id}`}>
      <h2 id={`chapter-${chapter.id}`}>{chapter.title}</h2>
      <p className="journey-date">
        <time dateTime={chapter.date}>{chapter.date}</time>
      </p>
      {chapter.problem && <p>{chapter.problem}</p>}
      <ul>
        {chapter.changes.map((change) => (
          <li key={change}>{change}</li>
        ))}
      </ul>
      {chapter.result && <p>{chapter.result}</p>}
      <p className="journey-sources">
        Sources:{' '}
        {chapter.sources.map((source, index) => (
          <span key={source.kind === 'commit' ? source.hash : source.heading}>
            {index > 0 ? ' · ' : null}
            {source.kind === 'notes' ? (
              source.heading
            ) : (
              <a href={`https://github.com/CHAOLIN99/lantern-floating-hawaii/commit/${source.hash}`}>
                {source.hash}
              </a>
            )}
          </span>
        ))}
      </p>
      {pairs.ok ? (
        <Compare pairs={pairs.pairs} frames={frames} eager={eager} />
      ) : (
        <p className="journey-error" role="alert">
          {pairs.error}
        </p>
      )}
    </section>
  );
}

export function Journey() {
  const journey = parseJourney(journeyData);
  const loaded = useCaptures();

  if (!journey.ok) {
    return (
      <article className="page-text journey">
        <h1>Journey</h1>
        <p className="journey-error" role="alert">
          The chapter list could not be read. {journey.error}
        </p>
      </article>
    );
  }

  return (
    <article className="page-text journey">
      <h1>Journey</h1>
      <p>
        How the scene developed, chapter by chapter. Each comparison is a pair of renders captured
        from that chapter&apos;s before and after commits.
      </p>
      {loaded.kind === 'loading' && <p>Loading the captured renders…</p>}
      {loaded.kind === 'error' && (
        <p className="journey-error" role="alert">
          {loaded.message}
        </p>
      )}
      {loaded.kind === 'ready' &&
        journey.value.map((chapter, index) => (
          <ChapterBlock
            key={chapter.id}
            chapter={chapter}
            captures={loaded.file.captures}
            frames={loaded.file.settings.frames}
            eager={index === 0}
          />
        ))}
    </article>
  );
}
