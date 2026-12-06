import { useState } from 'react';
import type { CaptureStill } from './captures';

export interface ComparePair {
  view: string;
  before: CaptureStill;
  after: CaptureStill;
}

// Flags other than the output path, so two renders of the same view can be
// compared without the screenshot filename counting as a difference.
function comparableFlags(flags: readonly string[]): string {
  const out: string[] = [];
  for (let i = 0; i < flags.length; i += 1) {
    const flag = flags[i];
    if (flag === undefined) continue;
    if (flag === '--screenshot') {
      i += 1;
      continue;
    }
    out.push(flag);
  }
  return out.join(' ');
}

export function Compare({
  pairs,
  frames,
  eager,
}: {
  pairs: readonly ComparePair[];
  frames: number;
  eager: boolean;
}) {
  const initial = pairs.find((pair) => pair.view === 'reference') ?? pairs[0];
  const [view, setView] = useState(initial?.view ?? 'reference');
  const [reveal, setReveal] = useState(50);
  const selected = pairs.find((pair) => pair.view === view) ?? pairs[0];
  if (!selected) return null;

  const { before, after } = selected;
  const beforeFlags = comparableFlags(before.flags);
  const afterFlags = comparableFlags(after.flags);
  const loading = eager ? 'eager' : 'lazy';

  return (
    <figure className="compare">
      <div className="compare-frame">
        <img
          src={`${import.meta.env.BASE_URL}journey/${before.webpFile}`}
          alt={`Before, ${before.view} camera, commit ${before.shortHash}`}
          width={before.width}
          height={before.height}
          loading={loading}
          decoding="async"
        />
        <div className="compare-after" style={{ clipPath: `inset(0 ${100 - reveal}% 0 0)` }}>
          <img
            src={`${import.meta.env.BASE_URL}journey/${after.webpFile}`}
            alt={`After, ${after.view} camera, commit ${after.shortHash}`}
            width={after.width}
            height={after.height}
            loading={loading}
            decoding="async"
          />
        </div>
        <div className="compare-divider" style={{ left: `${reveal}%` }} aria-hidden="true" />
      </div>
      <div className="compare-controls">
        <label className="compare-reveal">
          <span>Reveal the after image</span>
          <input
            type="range"
            min={0}
            max={100}
            step={1}
            value={reveal}
            aria-valuetext={`${reveal}% of the after image`}
            onChange={(event) => {
              const next = Number(event.target.value);
              if (Number.isInteger(next)) setReveal(next);
            }}
          />
        </label>
        <button type="button" aria-pressed={reveal === 0} onClick={() => setReveal(0)}>
          Before
        </button>
        <button type="button" aria-pressed={reveal === 100} onClick={() => setReveal(100)}>
          After
        </button>
        {pairs.length > 1 && (
          <div className="compare-views" role="group" aria-label="Camera">
            {pairs.map((pair) => (
              <button
                key={pair.view}
                type="button"
                aria-pressed={pair.view === selected.view}
                onClick={() => setView(pair.view)}
              >
                {pair.view}
              </button>
            ))}
          </div>
        )}
      </div>
      <figcaption>
        {`Before ${before.shortHash} · After ${after.shortHash} · ${selected.view} camera · ${before.width}×${before.height} · frame ${frames}`}
      </figcaption>
      {beforeFlags !== afterFlags && (
        <p className="compare-flags">
          Before and after were not rendered with the same flags. Before: {beforeFlags}. After: {afterFlags}.
        </p>
      )}
    </figure>
  );
}
