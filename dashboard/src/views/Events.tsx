import { useState } from 'preact/hooks';
import type { EventT } from '../types';
import { EventTable } from '../components/panels';

const LEVELS: EventT['severity'][] = ['info', 'warning', 'critical'];

export function Events({ events }: { events: EventT[] }) {
  const [min, setMin] = useState<EventT['severity']>('info');
  const [q, setQ] = useState('');
  const rank = (s: EventT['severity']) => LEVELS.indexOf(s);
  const ql = q.trim().toLowerCase();
  const rows = events.filter((e) => rank(e.severity) >= rank(min) && (!ql || e.code.includes(ql) || e.text.toLowerCase().includes(ql)));
  const download = () => {
    const blob = new Blob([events.map((e) => JSON.stringify(e)).join('\n') + '\n'], { type: 'application/x-ndjson' });
    const a = document.createElement('a');
    a.href = URL.createObjectURL(blob);
    a.download = 'stormguard-events.ndjson';
    a.click();
    URL.revokeObjectURL(a.href);
  };
  return (
    <div class="page">
      <div class="filters">
        <label>
          Minimum severity{' '}
          <select class="btn" value={min} onChange={(e) => setMin((e.target as HTMLSelectElement).value as EventT['severity'])}>
            {LEVELS.map((l) => (
              <option value={l}>{l}</option>
            ))}
          </select>
        </label>
        <input class="search" type="search" placeholder="Filter by code or text" value={q} onInput={(e) => setQ((e.target as HTMLInputElement).value)} />
        <span class="note">
          {rows.length} of {events.length}
        </span>
        <span class="spacer" />
        <button class="btn" onClick={download} disabled={!events.length}>
          Export NDJSON
        </button>
      </div>
      <div class="page-grid single">
        <section class="section">
          <EventTable events={rows} />
        </section>
      </div>
    </div>
  );
}
