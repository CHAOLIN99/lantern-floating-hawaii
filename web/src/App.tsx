import { useEffect, useRef } from 'react';
import { NavLink, Route, Routes, useLocation, useNavigate } from 'react-router-dom';
import { RendererStage } from './renderer/RendererStage';
import { setRendererTopInset } from './renderer/renderer';
import { PAGES } from './pages/pages';
import { LiveRenderPanel } from './pages/LiveRender';
import { Journey } from './pages/Journey';
import { References } from './pages/References';

// Presentation-style navigation: Left/Right arrow keys step through PAGES unless the focus is in
// the scene canvas (whose keys belong to the renderer) or in a text field.
function usePageArrowKeys(): void {
  const navigate = useNavigate();
  const { pathname } = useLocation();
  useEffect(() => {
    const onKey = (e: KeyboardEvent) => {
      if (e.key !== 'ArrowLeft' && e.key !== 'ArrowRight') return;
      if (e.altKey || e.ctrlKey || e.metaKey || e.shiftKey || e.defaultPrevented) return;
      const t = e.target;
      if (t instanceof HTMLCanvasElement || t instanceof HTMLInputElement ||
          t instanceof HTMLTextAreaElement || t instanceof HTMLSelectElement ||
          (t instanceof HTMLElement && t.isContentEditable)) {
        return;
      }
      const index = PAGES.findIndex((p) => p.path === pathname);
      const next = PAGES[index + (e.key === 'ArrowRight' ? 1 : -1)];
      if (index < 0 || !next) return;
      e.preventDefault();
      navigate(next.path);
    };
    // Capture phase: runs before the renderer's own document listener.
    window.addEventListener('keydown', onKey, true);
    return () => window.removeEventListener('keydown', onKey, true);
  }, [navigate, pathname]);
}

// On the live page the header floats, see-through, over the top of the scene. Its height goes to
// the layout (--header-height, for the settings column and the status box) and to the renderer, which keeps its own
// toolbar and panel below it.
function useHeaderHeight(onLive: boolean) {
  const headerRef = useRef<HTMLElement>(null);
  const layoutRef = useRef<HTMLDivElement>(null);
  useEffect(() => {
    const header = headerRef.current;
    const layout = layoutRef.current;
    if (!header || !layout) return;
    const update = () => {
      const height = header.getBoundingClientRect().height;
      layout.style.setProperty('--header-height', `${height}px`);
      setRendererTopInset(onLive ? height : 0);
    };
    update();
    const observer = new ResizeObserver(update);
    observer.observe(header);
    return () => observer.disconnect();
  }, [onLive]);
  return { headerRef, layoutRef };
}

export function App() {
  usePageArrowKeys();
  const { pathname } = useLocation();
  const onLive = pathname === '/';
  const index = PAGES.findIndex((p) => p.path === pathname);
  const { headerRef, layoutRef } = useHeaderHeight(onLive);

  return (
    <div ref={layoutRef} className={onLive ? 'layout layout-live' : 'layout'}>
      <header ref={headerRef} className="site-header">
        <p className="site-title">Lantern Floating Hawaiʻi</p>
        <nav aria-label="Pages">
          <ol className="page-nav">
            {PAGES.map((p, i) => (
              <li key={p.path}>
                <NavLink to={p.path} end>
                  <span className="page-number" aria-hidden="true">{i + 1}</span> {p.title}
                </NavLink>
              </li>
            ))}
          </ol>
        </nav>
        {index >= 0 && (
          <p className="page-hint">
            Page {index + 1} of {PAGES.length} · <kbd>←</kbd> <kbd>→</kbd> to move between pages
          </p>
        )}
      </header>
      <main className="site-main">
        <RendererStage active={onLive} />
        <Routes>
          <Route path="/" element={<LiveRenderPanel />} />
          <Route path="/journey" element={<Journey />} />
          <Route path="/references" element={<References />} />
          <Route path="*" element={<NotFound />} />
        </Routes>
      </main>
    </div>
  );
}

function NotFound() {
  return (
    <article className="page-text">
      <h1>Page not found</h1>
      <p>
        <NavLink to="/">Go to the live render</NavLink>
      </p>
    </article>
  );
}
