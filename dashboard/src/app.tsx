import { useEffect, useState } from 'preact/hooks';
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

  useEffect(() => {
    document.documentElement.dataset.theme = theme;
    writePref('sg-theme', theme);
  }, [theme]);
  useEffect(() => {
    history.replaceState(null, '', `#${view}`);
  }, [view]);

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
        <nav class="tabs" role="tablist">
          {VIEWS.map(([v, label]) => (
            <button key={v} class="tab" role="tab" aria-selected={view === v} onClick={() => setView(v)}>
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
            <span>
              <span class="k">t</span>
              <span class="num">{fmtClock(tm.t)}</span>
            </span>
          )}
          <span class={`source ${src}`} title="Where the telemetry on screen comes from">
            {SOURCE_LABEL[src] ?? src}
          </span>
          <button class="icon-btn" onClick={() => setTheme(theme === 'dark' ? 'light' : 'dark')} aria-label="Toggle colour theme">
            {theme === 'dark' ? 'Light' : 'Dark'}
          </button>
        </div>
      </header>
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
        <Live s={s} themeKey={theme} frozen={link !== 'ok'} />
      ) : view === 'diagnostics' ? (
        <Diagnostics tm={tm} />
      ) : view === 'events' ? (
        <Events events={s.events} />
      ) : (
        <Benchmarks tm={tm} />
      )}
    </div>
  );
}
