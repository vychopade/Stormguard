import { Fragment } from 'preact';
import { useEffect, useRef, useState } from 'preact/hooks';
import { store, type State } from './store';
import { Live } from './views/Live';
import { Diagnostics } from './views/Diagnostics';
import { Events } from './views/Events';
import { Benchmarks } from './views/Benchmarks';
import { Annunciator, AlarmBanner, alarms, linkState } from './components/Annunciator';
import { fmtClock } from './util';

const SOURCE_LABEL: Record<string, string> = { simulation: 'SIMULATION', replay: 'REPLAY', hardware: 'HARDWARE', simcar: 'QNX · SIMULATED CAR', none: 'NO DATA' };

type View = 'live' | 'diagnostics' | 'events' | 'benchmarks';
type Theme = 'dark' | 'light';
const VIEWS: [View, string][] = [
  ['live', 'Live'],
  ['diagnostics', 'Diagnostics'],
  ['events', 'Events'],
  ['benchmarks', 'Benchmarks'],
];

function readPref<T extends string>(k: string, ok: readonly T[], d: T): T {
  try {
    const v = localStorage.getItem(k) as T | null;
    return v && ok.includes(v) ? v : d;
  } catch {
    return d;
  }
}
function writePref(k: string, v: string) {
  try {
    localStorage.setItem(k, v);
  } catch {
    /* storage unavailable: preference is per-session only */
  }
}

const SHORTCUTS: [string, string][] = [
  ['Space or Esc', 'Stop the car (any mode)'],
  ['W A S D or arrow keys', 'Drive, while in Manual'],
  ['1 – 4', 'Live, Diagnostics, Events, Benchmarks'],
  ['T', 'Switch light and dark theme'],
  ['?', 'Show or hide this list'],
];

function ShortcutHelp({ onClose }: { onClose: () => void }) {
  return (
    <div class="shortcut-help" role="dialog" aria-label="Keyboard shortcuts">
      <div class="section-title">
        <span>Keyboard shortcuts</span>
        <button class="icon-btn" onClick={onClose}>
          Close
        </button>
      </div>
      <dl class="kv">
        {SHORTCUTS.map(([k, what]) => (
          <Fragment key={k}>
            <dt>
              <kbd>{k}</kbd>
            </dt>
            <dd>{what}</dd>
          </Fragment>
        ))}
      </dl>
    </div>
  );
}

function useStore(): State {
  const [, force] = useState(0);
  useEffect(() => store.subscribe(() => force((x) => x + 1)), []);
  return store.state;
}

// Staleness is judged on wall-clock receipt, since runtime time can be simulated.
function useNow(ms: number) {
  const [now, setNow] = useState(performance.now());
  useEffect(() => {
    const id = setInterval(() => setNow(performance.now()), ms);
    return () => clearInterval(id);
  }, []);
  return now;
}

export function App() {
  const s = useStore();
  const now = useNow(500);
  const initialView = (location.hash.slice(1) as View) || 'live';
  const [view, setView] = useState<View>(VIEWS.some(([v]) => v === initialView) ? initialView : 'live');
  const sysDark = typeof matchMedia !== 'undefined' && matchMedia('(prefers-color-scheme: dark)').matches;
  const [theme, setTheme] = useState<Theme>(() => readPref('sg-theme', ['dark', 'light'] as const, sysDark ? 'dark' : 'light'));
  const [help, setHelp] = useState(false);
  const tabs = useRef<HTMLElement>(null);

  useEffect(() => {
    document.documentElement.dataset.theme = theme;
    writePref('sg-theme', theme);
  }, [theme]);
  useEffect(() => {
    history.replaceState(null, '', `#${view}`);
  }, [view]);
  // Global shortcuts. Space and Esc (stop) belong to the driving strip.
  useEffect(() => {
    const down = (e: KeyboardEvent) => {
      const t = e.target as HTMLElement | null;
      if (e.ctrlKey || e.metaKey || e.altKey || (t && ['INPUT', 'SELECT', 'TEXTAREA'].includes(t.tagName))) return;
      if (e.key === '?') setHelp((h) => !h);
      else if (e.key === 'Escape') setHelp(false);
      else if (e.key === 't' || e.key === 'T') setTheme((x) => (x === 'dark' ? 'light' : 'dark'));
      else if (/^[1-4]$/.test(e.key)) setView(VIEWS[Number(e.key) - 1][0]);
    };
    window.addEventListener('keydown', down);
    return () => window.removeEventListener('keydown', down);
  }, []);
  const onTabKey = (e: KeyboardEvent) => {
    const i = VIEWS.findIndex(([v]) => v === view);
    const step = e.key === 'ArrowRight' ? 1 : e.key === 'ArrowLeft' ? -1 : 0;
    const to = e.key === 'Home' ? 0 : e.key === 'End' ? VIEWS.length - 1 : step ? (i + step + VIEWS.length) % VIEWS.length : -1;
    if (to < 0) return;
    e.preventDefault();
    e.stopPropagation();
    setView(VIEWS[to][0]);
    tabs.current?.querySelectorAll<HTMLButtonElement>('[role="tab"]')[to]?.focus();
  };

  const tm = s.latest;
  const gw = s.gateway;
  const link = linkState(s, now);
  const list = alarms(s, now);
  const src = tm?.source ?? 'none';

  return (
    <div class="shell">
      <header class="topbar">
        <div class="wordmark">
          StormGuard <span>Vehicle supervisory console</span>
        </div>
        <nav class="tabs" role="tablist" aria-label="Views" ref={tabs} onKeyDown={onTabKey}>
          {VIEWS.map(([v, label], i) => (
            <button key={v} class="tab" role="tab" aria-selected={view === v} tabIndex={view === v ? 0 : -1} aria-keyshortcuts={String(i + 1)} onClick={() => setView(v)}>
              {label}
            </button>
          ))}
        </nav>
        <div class="spacer" />
        <div class="meta">
          {tm && (
            <span class="hide-narrow">
              <span class="k">Runtime</span>
              {tm.runtime.process} · {tm.runtime.platform.replace(/\s*\(simulation\)$/, '')}
            </span>
          )}
          {tm && (
            <span class="hide-phone" title="Time since the runtime started">
              <span class="k">Run time</span>
              <span class="num">{fmtClock(tm.t)}</span>
            </span>
          )}
          <span class={`source ${src}`} title="Where the telemetry on screen comes from">
            {SOURCE_LABEL[src] ?? src}
          </span>
          <button class="icon-btn" onClick={() => setTheme(theme === 'dark' ? 'light' : 'dark')} aria-label={`Theme: ${theme}. Switch to ${theme === 'dark' ? 'light' : 'dark'}`} aria-keyshortcuts="T">
            Theme: {theme === 'dark' ? 'Dark' : 'Light'}
          </button>
          <button class="icon-btn" onClick={() => setHelp(!help)} aria-expanded={help} aria-keyshortcuts="?" title="Keyboard shortcuts">
            Keys
          </button>
        </div>
      </header>
      {help && <ShortcutHelp onClose={() => setHelp(false)} />}
      <Annunciator s={s} now={now} />
      <AlarmBanner list={list} />
      {!tm ? (
        view === 'benchmarks' ? (
          <Benchmarks tm={null} />
        ) : (
          <div class="empty-state">
            <div>
              <h2>{s.connected ? 'Waiting for the control runtime' : 'Connecting to the bridge'}</h2>
              <p>
                {s.connected ? (
                  <>
                    The bridge is up{gw ? <> and dialling <span class="mono">{gw.runtime}</span></> : null}. Start a runtime, for example
                  </>
                ) : (
                  <>Start the bridge, then a runtime, for example</>
                )}
              </p>
              <p>
                <code>./build/sim/sg-sim scenarios/demo_full.scn --realtime --port 7600</code>
              </p>
              <p class="note">No telemetry is shown until a runtime sends it.</p>
            </div>
          </div>
        )
      ) : view === 'live' ? (
        <Live s={s} themeKey={theme} frozen={link !== 'ok'} canSend={link === 'ok'} />
      ) : view === 'diagnostics' ? (
        <Diagnostics tm={tm} gw={gw} />
      ) : view === 'events' ? (
        <Events events={s.events} />
      ) : (
        <Benchmarks tm={tm} />
      )}
    </div>
  );
}
