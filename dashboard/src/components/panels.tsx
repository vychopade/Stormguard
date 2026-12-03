// Side-column panels of the live view. Each renders only what the runtime
// reported; missing values show an em dash, never a placeholder number.
import { useEffect, useRef, useState } from 'preact/hooks';
import type { EventT, Gateway, Mode, Telemetry } from '../types';
import {
  CHANNEL_LABEL, DASH, HAZARD_LABEL, HAZARD_STATUS, HEALTH_STATUS, MODE_LABEL, MODE_STATUS, UNIT_LABEL,
  fmt, fmtAgo, fmtClock, fmtDuration, fmtSigned, type Status,
} from '../util';
import { StatusIcon, StatusLabel } from './StatusIcon';
import { store } from '../store';

const unitLabel = (u: string) => u.replace(/degC/g, '°C').replace(/^index$/, '');
const SEV_STATUS: Record<EventT['severity'], Status> = { info: 'muted', warning: 'warn', critical: 'crit' };

function Section({ title, aside, children }: { title: string; aside?: preact.ComponentChildren; children: preact.ComponentChildren }) {
  return (
    <section class="section">
      <h2 class="section-title">
        <span>{title}</span>
        {aside != null && <span class="aside">{aside}</span>}
      </h2>
      {children}
    </section>
  );
}

function Meter({ value, max, status }: { value: number; max: number; status: Status }) {
  const pct = Math.max(0, Math.min(1, value / max)) * 100;
  return (
    <div class="meter" role="meter" aria-valuemin={0} aria-valuemax={max} aria-valuenow={value}>
      <i class={`bg-${status}`} style={{ width: `${pct}%` }} />
    </div>
  );
}

const riskStatus = (r: number): Status => (r >= 70 ? 'crit' : r >= 45 ? 'serious' : r >= 20 ? 'warn' : 'ok');

// Supervisor state ladder, least to most restrictive. Degraded sits beside
// Restricted (same speed cap, different cause), E-stop is the hardware state.
const LADDER: Mode[] = ['normal', 'caution', 'restricted', 'degraded', 'severe', 'safe_stop', 'estop'];
const LADDER_SHORT: Record<Mode, string> = {
  normal: 'NORM', caution: 'CAUT', restricted: 'RSTR', degraded: 'DEGR', severe: 'SEVR', safe_stop: 'SAFE', estop: 'E-STOP',
};
function ModeLadder({ active }: { active: Mode }) {
  return (
    <ol class="ladder" aria-label="Supervisor modes">
      {LADDER.map((x) => (
        <li key={x} class={x === active ? `on bg-${MODE_STATUS[x]}` : ''} aria-current={x === active ? 'step' : undefined} title={MODE_LABEL[x]}>
          {LADDER_SHORT[x]}
        </li>
      ))}
    </ol>
  );
}

// ------------------------------------------------------------------ state
export function StatePanel({ tm }: { tm: Telemetry }) {
  const m = tm.mode;
  const h = tm.hazard;
  const ms = MODE_STATUS[m.active];
  const hs = HAZARD_STATUS[h.class];
  const pending = m.pending !== m.active;
  return (
    <>
      <Section title="Operating mode" aside={`since ${fmtClock(m.since)}`}>
        <div class="status-block">
          <div class={`status-bar bg-${ms}`} />
          <div>
            <div class="mode-name">
              <StatusIcon status={ms} size={16} />
              {MODE_LABEL[m.active]}
            </div>
            <ModeLadder active={m.active} />
            <div class="mode-sub">
              Reason: {(m.reason || DASH).replace(/_/g, ' ')}
              {pending && <> · pending {MODE_LABEL[m.pending]}</>}
              {m.recovery_remaining_s > 0 && <> · recovery in {m.recovery_remaining_s.toFixed(1)} s</>}
            </div>
          </div>
        </div>
      </Section>
      <Section title="Road surface assessment" aside={h.awareness_degraded ? <StatusLabel status="warn">degraded awareness</StatusLabel> : undefined}>
        <div class="status-block">
          <div class={`status-bar bg-${hs}`} />
          <div>
            <div class="mode-name">
              <StatusIcon status={hs} size={16} />
              {HAZARD_LABEL[h.class]}
            </div>
            <div class="mode-sub">
              Recommends {MODE_LABEL[h.recommended]}
              {h.icing_predicted && (
                <>
                  {' · '}
                  <span class="st-serious">freezing predicted in {fmtDuration(h.time_to_freeze_s)}</span>
                </>
              )}
            </div>
          </div>
        </div>
        <p class="explain">{h.explanation || 'No assessment yet: waiting for sensor data.'}</p>
        <div class="risk-row">
          <div>
            <div class="metric-label">Risk index (0–100)</div>
            <div class="metric-value">{fmt(h.risk, 0)}</div>
            <Meter value={h.risk} max={100} status={riskStatus(h.risk)} />
          </div>
          <div>
            <div class="metric-label">Evidence confidence</div>
            <div class="metric-value">{fmt(h.confidence * 100, 0)}%</div>
            <Meter value={h.confidence} max={1} status={h.confidence < 0.5 ? 'warn' : 'muted'} />
          </div>
        </div>
        <dl class="kv" style={{ marginTop: '12px' }}>
          <dt>Surface (fused)</dt>
          <dd class="num">
            {fmt(h.surface_c, 1, '°C')}
            {h.surface_disagree && <span class="st-warn"> · sensors disagree</span>}
          </dd>
          <dt>Dew point</dt>
          <dd class="num">{fmt(h.dew_point_c, 1, '°C')}</dd>
          <dt>Surface trend</dt>
          <dd class="num">{h.trend_c_per_min == null ? DASH : `${fmtSigned(h.trend_c_per_min, 2)} °C/min`}</dd>
          <dt>Wetness index</dt>
          <dd class="num">
            {fmt(h.wetness, 2)} {h.wet ? '(wet)' : '(dry)'}
          </dd>
          <dt title="Inferred from the conductivity collapse at or below 0.5 °C; a plateau near 0 °C is supporting evidence">Film state (inferred)</dt>
          <dd>
            {h.freeze_observed ? (
              <StatusLabel status="crit">
                frozen (−{fmt((h.conductivity_drop ?? 0) * 100, 0)}%{h.freeze_plateau ? ', plateau' : ''})
              </StatusLabel>
            ) : h.wet ? 'liquid' : 'none detected'}
          </dd>
          <dt>IR emissivity correction</dt>
          <dd class="num">{h.ir_correction_c == null ? DASH : `${fmtSigned(h.ir_correction_c, 2)} °C`}</dd>
        </dl>
      </Section>
      <Section title="Contributing factors" aside="additive points">
        {h.factors.length === 0 ? (
          <p class="note">No factor is contributing.</p>
        ) : (
          <table class="grid factors">
            <thead>
              <tr>
                <th>Factor</th>
                <th class="r">Value</th>
                <th class="r">Points</th>
              </tr>
            </thead>
            <tbody>
              {h.factors.map((f) => (
                <tr key={f.code}>
                  <td title={f.code}>
                    <div class="f-label">{f.label}</div>
                    <span class="prov">{f.provenance}</span>
                  </td>
                  <td class="r num">
                    {fmt(f.value, Math.abs(f.value) < 10 ? 2 : 0)} {unitLabel(f.unit)}
                  </td>
                  <td class="r num">
                    <span class="contrib">
                      <i style={{ width: `${Math.min(100, (f.contribution / 55) * 100)}%` }} />
                    </span>
                    {f.contribution.toFixed(0)}
                  </td>
                </tr>
              ))}
            </tbody>
          </table>
        )}
      </Section>
    </>
  );
}

// ------------------------------------------------------------------ vehicle
export function VehiclePanel({ tm, readOnly }: { tm: Telemetry; readOnly: boolean }) {
  const v = tm.vehicle;
  const [demand, setDemand] = useState<number | null>(null);
  const timer = useRef<number | undefined>(undefined);
  const shown = demand ?? v.demand_rpm;
  useEffect(() => {
    if (demand != null && Math.abs(v.demand_rpm - demand) < 0.5) setDemand(null);
  }, [v.demand_rpm]);
  const onInput = (x: number) => {
    setDemand(x);
    clearTimeout(timer.current);
    timer.current = window.setTimeout(() => store.send({ cmd: 'set_demand', rpm: x }), 80);
  };
  const power: Status = v.estop ? 'crit' : v.motor_power ? 'ok' : 'warn';
  return (
    <Section title="Drive" aside={`cap ${fmt(v.cap_rpm, 0)} rpm`}>
      <div class="ctl-row">
        <label for="demand">Driver demand</label>
        <input id="demand" type="range" min={0} max={150} step={1} value={shown} disabled={readOnly} onInput={(e) => onInput(Number((e.target as HTMLInputElement).value))} />
        <span class="num r">{shown.toFixed(0)}</span>
      </div>
      <dl class="kv">
        <dt>Setpoint (after cap, slew)</dt>
        <dd class="num">{fmt(v.setpoint_rpm, 1, 'rpm')}</dd>
        <dt>Measured wheel speed</dt>
        <dd class="num">{fmt(v.measured_rpm, 1, 'rpm')}</dd>
        <dt>PWM commanded / applied</dt>
        <dd class="num">
          {v.pwm_cmd} / {v.pwm_applied}
        </dd>
        <dt>Motor current (driver CS)</dt>
        <dd class="num">{v.motor_current_a == null ? 'not measured' : fmt(v.motor_current_a, 2, 'A')}</dd>
        <dt>Motor driver</dt>
        <dd>
          <StatusLabel status={v.driver_fault ? 'crit' : 'ok'}>{v.driver_fault ? 'FAULT asserted' : 'no fault'}</StatusLabel>
        </dd>
        <dt>Motor enable</dt>
        <dd>{v.motor_enable ? 'enabled' : 'disabled'}</dd>
        <dt>Motor supply</dt>
        <dd>
          <StatusLabel status={power}>{v.estop ? 'cut by E-stop' : v.motor_power ? 'present' : 'absent'}</StatusLabel>
        </dd>
        <dt>MCU watchdog</dt>
        <dd>
          <StatusLabel status={v.mcu_failsafe ? 'crit' : 'ok'}>{v.mcu_failsafe ? 'failsafe' : 'armed'}</StatusLabel>
        </dd>
      </dl>
      {readOnly && <p class="note">Replay is read-only.</p>}
    </Section>
  );
}

// ------------------------------------------------------------------ sensors
export function SensorsPanel({ tm }: { tm: Telemetry }) {
  return (
    <Section title="Sensors">
      <table class="grid">
        <thead>
          <tr>
            <th>Channel</th>
            <th class="r">Value</th>
            <th>Health</th>
            <th class="r">Age</th>
          </tr>
        </thead>
        <tbody>
          {tm.channels.map((c) => {
            const st = HEALTH_STATUS[c.health];
            const unit = UNIT_LABEL[c.unit] ?? c.unit;
            const digits = c.id === 'wetness' ? 2 : c.id === 'pressure' || c.id === 'humidity' ? 0 : 1;
            return (
              <tr key={c.id}>
                <td>{CHANNEL_LABEL[c.id] ?? c.id}</td>
                <td class="r num">{fmt(c.value, digits, unit)}</td>
                <td>
                  <StatusLabel status={st}>{c.health}</StatusLabel>
                </td>
                <td class="r num">{c.age_ms == null ? DASH : c.age_ms < 10000 ? `${c.age_ms} ms` : fmtDuration(c.age_ms / 1000)}</td>
              </tr>
            );
          })}
        </tbody>
      </table>
    </Section>
  );
}

// ------------------------------------------------------------------ link
export function LinkPanel({ tm }: { tm: Telemetry }) {
  const l = tm.link;
  return (
    <Section title="MCU link" aside="UART · COBS · CRC-16">
      <dl class="kv">
        <dt>State</dt>
        <dd>
          <StatusLabel status={l.alive ? 'ok' : 'crit'}>{l.alive ? `alive, ${l.age_ms ?? DASH} ms` : 'lost'}</StatusLabel>
        </dd>
        <dt>Frames OK</dt>
        <dd class="num">{l.frames_ok}</dd>
        <dt>CRC / framing errors</dt>
        <dd class="num">
          {l.crc_errors} / {l.framing_errors}
        </dd>
        <dt>Sequence gaps</dt>
        <dd class="num">{l.seq_gaps}</dd>
        <dt>Link losses</dt>
        <dd class="num">{l.losses}</dd>
        <dt>Round trip p50 / p99</dt>
        <dd class="num">{tm.timing.link_rtt_us.n ? `${(tm.timing.link_rtt_us.p50 / 1000).toFixed(1)} / ${(tm.timing.link_rtt_us.p99 / 1000).toFixed(1)} ms` : DASH}</dd>
      </dl>
    </Section>
  );
}

// ------------------------------------------------------------------ forecast
export function ForecastPanel({ tm, gw }: { tm: Telemetry; gw: Gateway | null }) {
  const f = tm.forecast;
  const ws = gw?.weather;
  const gst: Status = !ws ? 'muted' : ws.state === 'ok' ? 'ok' : ws.state === 'cached' || ws.state === 'stale' ? 'warn' : ws.state === 'failed' ? 'serious' : 'muted';
  return (
    <Section title="Forecast context" aside="advisory, not safety-critical">
      <dl class="kv">
        <dt>Gateway</dt>
        <dd>
          <StatusLabel status={gst}>{ws ? `${ws.provider} · ${ws.state}` : 'bridge offline'}</StatusLabel>
        </dd>
        {ws?.last_error && (
          <>
            <dt>Last error</dt>
            <dd class="st-serious" title={ws.last_error}>
              {ws.last_error.slice(0, 36)}
            </dd>
          </>
        )}
        <dt>In controller</dt>
        <dd>{f.valid ? `yes, ${fmtDuration(f.age_s)} old${f.from_cache ? ' (cached)' : ''}` : 'none (sensors only)'}</dd>
        {f.valid && (
          <>
            <dt>Precip. next 1 h</dt>
            <dd class="num">
              {fmt((f.precip_prob_1h ?? 0) * 100, 0)}% · {fmt(f.precip_mm_1h, 1, 'mm')}
            </dd>
            <dt>Min temp next 3 h</dt>
            <dd class="num">{fmt(f.temp_min_3h_c, 1, '°C')}</dd>
            <dt>Freezing precip.</dt>
            <dd>{f.freezing_precip ? <StatusLabel status="serious">forecast</StatusLabel> : 'not forecast'}</dd>
          </>
        )}
        {ws?.last_ok_unix ? (
          <>
            <dt>Last fetch</dt>
            <dd>{fmtAgo(ws.last_ok_unix)}</dd>
          </>
        ) : null}
      </dl>
    </Section>
  );
}

// ------------------------------------------------------------------ sim controls
const ENV = [
  { key: 'air_temp', label: 'Air temp', unit: '°C', min: -20, max: 15, step: 0.5, def: 2 },
  { key: 'surface_temp', label: 'Surface temp', unit: '°C', min: -20, max: 15, step: 0.5, def: 1 },
  { key: 'humidity', label: 'Humidity', unit: '%', min: 10, max: 100, step: 1, def: 85 },
  { key: 'wetness', label: 'Surface water', unit: '0–1', min: 0, max: 1, step: 0.05, def: 0 },
];
const TARGETS = ['ir', 'contact', 'bme', 'wetness', 'encoder', 'link'];
const KINDS = ['stale', 'invalid', 'spike', 'stuck', 'offset', 'disconnect'];

export function SimPanel({ tm }: { tm: Telemetry }) {
  const [vals, setVals] = useState<Record<string, number>>(() => Object.fromEntries(ENV.map((e) => [e.key, e.def])));
  const [ramp, setRamp] = useState(60);
  const [target, setTarget] = useState('ir');
  const [kind, setKind] = useState('stale');
  const [dur, setDur] = useState(10);
  return (
    <Section title="Simulation controls" aside="affect the simulated world only">
      {ENV.map((e) => (
        <div class="ctl-row" key={e.key}>
          <label for={`env-${e.key}`}>{e.label}</label>
          <input id={`env-${e.key}`} type="range" min={e.min} max={e.max} step={e.step} value={vals[e.key]} onInput={(ev) => setVals({ ...vals, [e.key]: Number((ev.target as HTMLInputElement).value) })} />
          <span class="num r">{vals[e.key].toFixed(e.step < 1 ? (e.step < 0.1 ? 2 : 1) : 0)}</span>
        </div>
      ))}
      <div class="btn-row">
        <button class="btn" onClick={() => ENV.forEach((e) => store.send({ cmd: 'sim_set', key: e.key, value: vals[e.key] }))}>
          Apply now
        </button>
        <button class="btn" onClick={() => ENV.forEach((e) => store.send({ cmd: 'sim_set', key: e.key, value: vals[e.key], ramp_s: ramp }))}>
          Ramp over
        </button>
        <select class="btn" value={ramp} onChange={(e) => setRamp(Number((e.target as HTMLSelectElement).value))} aria-label="Ramp duration">
          {[30, 60, 120, 300].map((s) => (
            <option value={s}>{s} s</option>
          ))}
        </select>
      </div>
      <div class="ctl-sep" />
      <div class="btn-row">
        <select class="btn" value={target} onChange={(e) => setTarget((e.target as HTMLSelectElement).value)} aria-label="Fault target">
          {TARGETS.map((t) => (
            <option value={t}>{t}</option>
          ))}
        </select>
        <select class="btn" value={kind} onChange={(e) => setKind((e.target as HTMLSelectElement).value)} aria-label="Fault kind">
          {KINDS.map((k) => (
            <option value={k}>{k}</option>
          ))}
        </select>
        <select class="btn" value={dur} onChange={(e) => setDur(Number((e.target as HTMLSelectElement).value))} aria-label="Fault duration">
          {[5, 10, 30, 0].map((d) => (
            <option value={d}>{d ? `${d} s` : 'latched'}</option>
          ))}
        </select>
        <button class="btn" onClick={() => store.send({ cmd: 'fault', target, kind, duration_s: dur, value: kind === 'offset' ? 4 : 0 })}>
          Inject fault
        </button>
        <button class="btn" onClick={() => store.send({ cmd: 'clear_fault', target: 'all' })}>
          Clear all
        </button>
      </div>
      <div class="btn-row">
        <button class="btn danger" aria-pressed={tm.vehicle.estop} onClick={() => store.send({ cmd: 'estop', on: !tm.vehicle.estop })}>
          {tm.vehicle.estop ? 'Release simulated E-stop' : 'Press simulated E-stop'}
        </button>
      </div>
    </Section>
  );
}

// ------------------------------------------------------------------ events
export function EventTable({ events, limit, compact }: { events: EventT[]; limit?: number; compact?: boolean }) {
  const rows = (limit ? events.slice(-limit) : events).slice().reverse();
  if (!rows.length) return <p class="note" style={{ padding: '8px 0' }}>No events recorded since the runtime started.</p>;
  return (
    <table class="grid events">
      <thead>
        <tr>
          <th style={{ width: '72px' }}>Time</th>
          <th style={{ width: '96px' }}>Severity</th>
          {!compact && <th style={{ width: '140px' }}>Code</th>}
          <th>Message</th>
        </tr>
      </thead>
      <tbody>
        {rows.map((e) => (
          <tr key={`${e.source}-${e.seq}`}>
            <td class="num">{fmtClock(e.t)}</td>
            <td>
              <StatusLabel status={SEV_STATUS[e.severity]}>{e.severity}</StatusLabel>
            </td>
            {!compact && <td class="ev-code">{e.code}</td>}
            <td class="ev-text">
              {compact && <span class="ev-code">{e.code} </span>}
              {e.text}
            </td>
          </tr>
        ))}
      </tbody>
    </table>
  );
}
