// Side-column panels of the live view. Each renders only what the runtime
// reported; missing values show an em dash, never a placeholder number.
import { useEffect, useRef, useState } from 'preact/hooks';
import type { EventT, Gateway, Mode, Telemetry } from '../types';
import {
  CHANNEL_LABEL, DASH, HAZARD_LABEL, HAZARD_STATUS, HEALTH_STATUS, MODE_LABEL, MODE_STATUS, UNIT_LABEL,
  fmt, fmtAgo, fmtClock, fmtDuration, fmtSigned, fmtUs, type Status,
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


// Supervisor state ladder, least to most restrictive. Degraded sits beside
// Restricted (same speed cap, different cause), E-stop is the hardware state.
const LADDER: Mode[] = ['normal', 'caution', 'restricted', 'degraded', 'severe', 'safe_stop', 'estop'];
function ModeLadder({ active, pending }: { active: Mode; pending: Mode | null }) {
  return (
    <ol class="ladder" aria-label="Supervisor modes, least to most restrictive">
      {LADDER.map((x) => {
        const on = x === active;
        const next = !on && x === pending;
        return (
          <li key={x} class={`${on ? `on st-${MODE_STATUS[x]}` : ''}${next ? ' pending' : ''}`} aria-current={on ? 'step' : undefined}>
            <i class={`mk${on ? ` bg-${MODE_STATUS[x]}` : ''}`} />
            <span>{MODE_LABEL[x]}</span>
            {on && <em>active</em>}
            {next && <em>pending</em>}
          </li>
        );
      })}
    </ol>
  );
}

/** Number with its unit set apart, so values scan quickly. */
export function U(v: number | null | undefined, digits: number, unit: string) {
  if (v == null || !Number.isFinite(v)) return DASH;
  return (
    <>
      {fmt(v, digits)}
      <span class="u"> {unit}</span>
    </>
  );
}

const REASON_TEXT: Record<string, string> = {
  hazard: 'road assessment',
  sensor: 'sensor problem',
  sensors: 'sensor problem',
  link: 'MCU link',
  estop: 'E-stop',
  operator: 'operator',
};
const reasonText = (r: string) => REASON_TEXT[r] ?? (r ? r.replace(/_/g, ' ') : DASH);

// Core explanations use "C" for degrees and "->" for transitions; tidy for display only.
export const tidy = (t: string) =>
  t
    .replace(/(\d) C\b/g, '$1 °C')
    .replace(/ C\/min/g, ' °C/min')
    .replace(/\s->\s/g, ' → ')
    .replace(/\b(icing_possible|icing_likely|frost_risk|safe_stop)\b/g, (m) => m.replace('_', ' '));

const riskStatus = (r: number): Status => (r >= 70 ? 'crit' : r >= 45 ? 'serious' : r >= 20 ? 'warn' : 'muted');

// ------------------------------------------------------------------ supervisor
export function ModePanel({ tm }: { tm: Telemetry }) {
  const m = tm.mode;
  const ms = MODE_STATUS[m.active];
  const pending = m.pending !== m.active;
  return (
    <Section title="Supervisor" aside={`since t ${fmtClock(m.since)}`}>
      <div class={`state-block lg bd-${ms}`}>
        <div class={`state-name st-${ms === 'ok' ? 'plain' : ms}`}>
          <StatusIcon status={ms} size={18} />
          <span>{MODE_LABEL[m.active]}</span>
        </div>
        <div class="state-meta">
          Set by {reasonText(m.reason)}
          {pending && <> · moving to {MODE_LABEL[m.pending]}</>}
          {m.recovery_remaining_s > 0 && <> · recovery hold {m.recovery_remaining_s.toFixed(0)} s</>}
        </div>
      </div>
      <ModeLadder active={m.active} pending={pending ? m.pending : null} />
    </Section>
  );
}

const PROV_SHORT: Record<string, string> = { measured: 'meas', derived: 'deriv', forecast: 'fcst', system: 'sys' };

/** Risk index meter with the display bands (20 / 45 / 70) marked. */
function RiskMeter({ risk }: { risk: number }) {
  return (
    <div class="meter ticks" role="meter" aria-valuemin={0} aria-valuemax={100} aria-valuenow={risk} aria-label="Risk index">
      <i class={`bg-${riskStatus(risk)}`} style={{ width: `${Math.max(0, Math.min(100, risk))}%` }} />
      {[20, 45, 70].map((x) => (
        <b key={x} style={{ left: `${x}%` }} />
      ))}
    </div>
  );
}

export function HazardPanel({ tm }: { tm: Telemetry }) {
  const h = tm.hazard;
  const hs = HAZARD_STATUS[h.class];
  return (
    <Section title="Road surface" aside={h.awareness_degraded ? <StatusLabel status="warn">reduced awareness</StatusLabel> : `inferred · recommends ${MODE_LABEL[h.recommended].toLowerCase()}`}>
      <div class={`state-block bd-${hs}`}>
        <div class={`state-name sm st-${hs === 'ok' ? 'plain' : hs}`}>
          <StatusIcon status={hs} size={15} />
          <span>{HAZARD_LABEL[h.class]}</span>
        </div>
        <p class="explain">{h.explanation ? tidy(h.explanation) : 'Waiting for the first sensor readings.'}</p>
        {h.icing_predicted && (
          <p class="callout st-serious">
            <StatusIcon status="serious" />
            Surface predicted to reach 0 °C in {fmtDuration(h.time_to_freeze_s)}
          </p>
        )}
      </div>
      <div class="gauge-row">
        <div>
          <div class="metric-label">Risk index</div>
          <div class="metric-value num">
            {fmt(h.risk, 0)}
            <span class="u"> / 100</span>
          </div>
          <RiskMeter risk={h.risk} />
        </div>
        <div>
          <div class="metric-label">Evidence confidence</div>
          <div class="metric-value num">
            {fmt(h.confidence * 100, 0)}
            <span class="u"> %</span>
          </div>
          <Meter value={h.confidence} max={1} status={h.confidence < 0.5 ? 'warn' : 'muted'} />
        </div>
      </div>
    </Section>
  );
}

// Why the road surface is classified the way it is: each factor's reading and
// the points it adds to the risk index.
export function EvidencePanel({ tm }: { tm: Telemetry }) {
  const h = tm.hazard;
  return (
    <Section title="Why: contributing evidence" aside="points added to risk">
      {h.factors.length === 0 ? (
        <p class="note flush">No factor is contributing.</p>
      ) : (
        <table class="grid factors">
          <tbody>
            {h.factors.map((f) => (
              <tr key={f.code} class={f.contribution > 0 ? '' : 'zero'}>
                <td title={`${f.code} · ${f.provenance}`}>
                  {tidy(f.label)} <span class="prov">{PROV_SHORT[f.provenance] ?? f.provenance}</span>
                </td>
                <td class="r num">
                  {fmt(f.value, Math.abs(f.value) < 10 ? 2 : 0)}
                  <span class="u"> {unitLabel(f.unit)}</span>
                </td>
                <td class="r num pts">{f.contribution > 0 ? `+${f.contribution.toFixed(0)}` : '0'}</td>
              </tr>
            ))}
          </tbody>
        </table>
      )}
    </Section>
  );
}

export function SurfaceReadingsPanel({ tm }: { tm: Telemetry }) {
  const h = tm.hazard;
  return (
    <Section title="Surface readings">
      <dl class="kv">
        <dt>Surface, fused</dt>
        <dd class="num">
          {U(h.surface_c, 1, '°C')}
          {h.surface_disagree && (
            <>
              {' '}
              <StatusLabel status="warn">disagree</StatusLabel>
            </>
          )}
        </dd>
        <dt>Dew point</dt>
        <dd class="num">{U(h.dew_point_c, 1, '°C')}</dd>
        <dt>Surface trend</dt>
        <dd class="num">{h.trend_c_per_min == null ? DASH : <>{fmtSigned(h.trend_c_per_min, 2)}<span class="u"> °C/min</span></>}</dd>
        <dt>Wetness index</dt>
        <dd class="num">
          {fmt(h.wetness, 2)} <span class="u">{h.wet ? 'wet' : 'dry'}</span>
        </dd>
        <dt title="Inferred from the conductivity collapse at or below 0.5 °C; a plateau near 0 °C is supporting evidence">Film state</dt>
        <dd>
          {h.freeze_observed ? (
            <StatusLabel status="crit">
              frozen (−{fmt((h.conductivity_drop ?? 0) * 100, 0)}%{h.freeze_plateau ? ', plateau' : ''})
            </StatusLabel>
          ) : h.wet ? 'liquid' : 'none detected'}
        </dd>
        <dt class="grp">Corrections applied</dt>
        <dt class="t3">IR emissivity</dt>
        <dd class="num t3">{h.ir_correction_c == null ? DASH : `${fmtSigned(h.ir_correction_c, 2)} °C`}</dd>
        <dt class="t3">Contact sensor lag</dt>
        <dd class="num t3">{h.lag_comp_c == null ? DASH : `${fmtSigned(h.lag_comp_c, 2)} °C`}</dd>
      </dl>
      <p class="note">Hazards are inferred from temperature, moisture and trend. Nothing here measures friction.</p>
    </Section>
  );
}

// ------------------------------------------------------------------ real-time
export function TimingPanel({ tm }: { tm: Telemetry }) {
  const T = tm.timing;
  const rtt = T.link_rtt_us;
  const p99 = (s: { n: number; p99: number } | undefined) => (T.measured && s && s.n ? fmtUs(s.p99) : DASH);
  return (
    <Section title="Real-time loop" aside={T.measured ? `${tm.runtime.sched}` : 'not measured'}>
      {!T.measured && <p class="note flush">Simulated time: loop timing is only measured by sg-controld on QNX.</p>}
      <dl class="kv">
        <dt>Period / deadline</dt>
        <dd class="num">{T.measured ? fmtUs(T.deadline_us) : DASH}</dd>
        <dt>Cycles</dt>
        <dd class="num">{T.measured ? T.cycles : DASH}</dd>
        <dt>Deadline misses</dt>
        <dd class="num">{!T.measured ? DASH : T.deadline_misses ? <StatusLabel status="serious">{String(T.deadline_misses)}</StatusLabel> : '0'}</dd>
        <dt>Wake latency p99</dt>
        <dd class="num">{p99(T.wake_latency_us)}</dd>
        <dt>Release jitter p99</dt>
        <dd class="num">{p99(T.jitter_us)}</dd>
        <dt>Cycle exec p99</dt>
        <dd class="num">{p99(T.exec_us)}</dd>
        <dt>Sensor → decision p99</dt>
        <dd class="num">{p99(T.sensor_to_decision_us)}</dd>
        <dt>Controller CPU</dt>
        <dd class="num">{T.measured && T.process_cpu_pct != null ? `${T.process_cpu_pct.toFixed(1)} %` : DASH}</dd>
        <dt>Link RTT p50 / p99</dt>
        <dd class="num">
          {rtt.n ? `${(rtt.p50 / 1000).toFixed(1)} / ${(rtt.p99 / 1000).toFixed(1)} ms` : DASH}
          {rtt.n > 0 && !T.measured && <span class="dim"> modelled</span>}
        </dd>
      </dl>
    </Section>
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
    <Section title="Drive output" aside="top to bottom: request to motor">
      <div class="ctl-row">
        <label for="demand">{tm.car ? 'Line-following speed' : 'Driver demand'}</label>
        <input id="demand" type="range" min={0} max={150} step={1} value={shown} disabled={readOnly} onInput={(e) => onInput(Number((e.target as HTMLInputElement).value))} />
        <span class="num r">
          {shown.toFixed(0)}
          <span class="u"> rpm</span>
        </span>
      </div>
      <dl class="kv chain">
        <dt>Requested</dt>
        <dd class="num">{U(v.demand_rpm, 0, 'rpm')}</dd>
        <dt>Mode cap</dt>
        <dd class="num">{U(v.cap_rpm, 0, 'rpm')}</dd>
        <dt class="em">Setpoint (after cap, slew)</dt>
        <dd class="num em">{U(v.setpoint_rpm, 1, 'rpm')}</dd>
        <dt class="em">Measured wheel speed</dt>
        <dd class="num em">{U(v.measured_rpm, 1, 'rpm')}</dd>
        <dt>PWM commanded / applied</dt>
        <dd class="num">
          {v.pwm_cmd} / {v.pwm_applied}
        </dd>
        <dt class="grp">Motor</dt>
        <dt>Driver</dt>
        <dd>
          <StatusLabel status={v.driver_fault ? 'crit' : 'ok'}>{v.driver_fault ? 'FAULT asserted' : 'no fault'}</StatusLabel>
        </dd>
        <dt>Supply</dt>
        <dd>
          <StatusLabel status={power}>{v.estop ? 'cut by E-stop' : v.motor_power ? 'present' : 'absent'}</StatusLabel>
        </dd>
        <dt>Enable</dt>
        <dd>{v.motor_enable ? 'enabled' : 'disabled'}</dd>
        <dt>MCU watchdog</dt>
        <dd>
          <StatusLabel status={v.mcu_failsafe ? 'crit' : 'ok'}>{v.mcu_failsafe ? 'failsafe' : 'armed'}</StatusLabel>
        </dd>
        <dt class="t3">Current (driver CS)</dt>
        <dd class="num t3">{v.motor_current_a == null ? 'not measured' : U(v.motor_current_a, 2, 'A')}</dd>
      </dl>
      {readOnly && <p class="note">Replay is read-only.</p>}
    </Section>
  );
}

// ------------------------------------------------------------------ sensors
export function SensorsPanel({ tm }: { tm: Telemetry }) {
  const healthy = tm.channels.filter((c) => c.health === 'ok').length;
  return (
    <Section title="Sensor channels" aside={healthy === tm.channels.length ? `all ${healthy} healthy` : `${healthy} of ${tm.channels.length} healthy`}>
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
    <Section title="Weather forecast" aside="advisory only">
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
              {fmt((f.precip_prob_1h ?? 0) * 100, 0)}% · {U(f.precip_mm_1h, 1, 'mm')}
            </dd>
            <dt>Min temp next 3 h</dt>
            <dd class="num">{U(f.temp_min_3h_c, 1, '°C')}</dd>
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
    <Section title="Simulation controls" aside="simulated world only">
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
const SEV_TEXT: Record<EventT['severity'], string> = { info: 'Info', warning: 'Warning', critical: 'Critical' };
/** Alarm and event journal, newest first. Only warnings and criticals carry colour. */
export function EventTable({ events, limit }: { events: EventT[]; limit?: number; compact?: boolean }) {
  const rows = (limit ? events.slice(-limit) : events).slice().reverse();
  if (!rows.length) return <p class="note" style={{ padding: '8px 0' }}>No events recorded since the runtime started.</p>;
  return (
    <table class="grid journal">
      <thead>
        <tr>
          <th class="c-t">Time</th>
          <th class="c-sev">Severity</th>
          <th class="c-code">Source</th>
          <th>Message</th>
        </tr>
      </thead>
      <tbody>
        {rows.map((e) => {
          const st = SEV_STATUS[e.severity];
          return (
            <tr key={`${e.source}-${e.seq}`} class={`sev-${e.severity}`}>
              <td class="num">{fmtClock(e.t)}</td>
              <td>{st === 'muted' ? <span class="dim">{SEV_TEXT[e.severity]}</span> : <StatusLabel status={st}>{SEV_TEXT[e.severity]}</StatusLabel>}</td>
              <td class="ev-code">{e.code}</td>
              <td class="ev-text">{tidy(e.text)}</td>
            </tr>
          );
        })}
      </tbody>
    </table>
  );
}

// ------------------------------------------------------------------ envelope
const DRIVER_LABEL: Record<string, string> = {
  dry: 'dry surface',
  wet: 'wet surface',
  wet_below_zero: 'wet and below 0 °C',
  moisture: 'moisture present',
  moisture_cold: 'moisture near freezing',
  film_frozen: 'film freeze observed',
  freeze_predicted: 'freeze predicted ahead',
  low_confidence: 'low confidence in the surface estimate',
};
export function EnvelopePanel({ tm }: { tm: Telemetry }) {
  const e = tm.envelope;
  const v = tm.vehicle;
  const d = tm.drive;
  const cap = e?.enabled ? e.cap_rpm : v.cap_rpm;
  const st: Status = !e?.enabled ? 'muted' : e.speed_scale >= 0.9 ? 'muted' : e.speed_scale >= 0.6 ? 'warn' : 'serious';
  const stopped = v.estop || v.mcu_failsafe || (d != null && (d.binding === 'stopped' || !d.armed));
  return (
    <Section title="Speed envelope" aside={e ? (e.enabled ? `${e.policy} policy` : 'envelope off') : 'mode cap'}>
      <div class="readout-row">
        <div>
          <div class="metric-label">Weather cap</div>
          <div class="metric-value lg num">
            {fmt(cap, 0)}
            <small> rpm</small>
          </div>
        </div>
        <div>
          <div class="metric-label">Output permitted</div>
          <div class={`metric-value lg num${stopped ? ' st-crit' : ''}`}>
            {d ? Math.round(stopped ? 0 : d.permitted_pct) : fmt(v.setpoint_rpm, 0)}
            <small>{d ? ' %' : ' rpm'}</small>
          </div>
        </div>
      </div>
      {e && <Meter value={e.speed_scale} max={1} status={st} />}
      {e && (
        <dl class="kv">
          <dt>Driven by</dt>
          <dd>
            <StatusLabel status={st}>{DRIVER_LABEL[e.driver] ?? e.driver}</StatusLabel>
          </dd>
          <dt>Friction assumed (μ)</dt>
          <dd class="num">
            {fmt(e.mu_assumed, 2)} <span class="dim">now {fmt(e.mu_now, 2)}</span>
          </dd>
          <dt>Acceleration limit</dt>
          <dd class="num">{U(e.accel_rpm_s, 0, 'rpm/s')}</dd>
          <dt>Look-ahead / uncertainty</dt>
          <dd class="num">
            {fmt(e.lookahead_penalty, 2)} / {fmt(e.uncertainty_penalty, 2)}
          </dd>
        </dl>
      )}
      <p class="note">{stopped ? 'Output is held at zero: ' + (v.estop ? 'E-stop pressed.' : v.mcu_failsafe ? 'MCU failsafe.' : 'car stopped or not armed.') : 'μ is an assumption per surface class, not a measurement.'}</p>
    </Section>
  );
}

// ------------------------------------------------------------------ car
const LIMITER_LABEL: Record<string, string> = {
  demand: 'driver demand',
  curve: 'curve slowdown',
  obstacle: 'obstacle ahead',
  obstacle_hold: 'holding for obstacle',
  range_sensor: 'range sensor unusable',
};

/** Three line-sensor bars plus the computed line position (−1 left … +1 right). */
function LineStrip({ line }: { line: NonNullable<Telemetry['car']>['line'] }) {
  const x = 50 + Math.max(-1, Math.min(1, line.position)) * 40;
  return (
    <svg class="linestrip" viewBox="0 0 100 34" role="img" aria-label={`Line sensors ${line.darkness.map((d) => d.toFixed(2)).join(', ')}; position ${line.position.toFixed(2)}`}>
      {line.darkness.map((d, i) => {
        const cx = 10 + i * 40;
        const h = Math.max(0, Math.min(1, d)) * 22;
        return (
          <g key={i}>
            <rect x={cx - 6} y={2} width={12} height={22} rx={2} class="ls-bg" />
            <rect x={cx - 6} y={24 - h} width={12} height={h} rx={2} class="ls-fg" />
          </g>
        );
      })}
      <line x1={10} x2={90} y1={30} y2={30} class="ls-axis" />
      {line.seen && <circle cx={x} cy={30} r={3} class="ls-pos" />}
    </svg>
  );
}

export function CarPanel({ tm }: { tm: Telemetry }) {
  const c = tm.car;
  if (!c) return null;
  const lineSt: Status = !c.line.valid ? 'crit' : c.line.lost ? 'crit' : c.line.seen ? 'ok' : 'warn';
  const lineText = !c.line.valid ? 'no sensor data' : c.line.lost ? 'lost' : c.line.seen ? `on line, ${fmtSigned(c.line.position, 2)}` : `searching ${c.line.missing_ms} ms`;
  // The governor's cap matters only when it is below what the envelope allows.
  const obsLimits = c.obstacle_cap_rpm != null && c.obstacle_cap_rpm < (tm.envelope?.cap_rpm ?? tm.vehicle.cap_rpm);
  const obsSt: Status = c.range_fallback ? 'serious' : c.obstacle_hold ? 'crit' : obsLimits ? 'warn' : 'ok';
  const rwuSt: Status = c.rwu.alive ? 'ok' : 'serious';
  // Guidance reports its own limiter; the envelope cap is applied after it.
  const envLimits = c.limiter === 'demand' && tm.envelope?.enabled && c.forward_demand_rpm > tm.envelope.cap_rpm + 0.5;
  const limiter = envLimits ? 'safety envelope' : (LIMITER_LABEL[c.limiter] ?? c.limiter);
  return (
    <Section title="Vehicle" aside={`limited by ${limiter}`}>
      <div class="readout-row">
        <div>
          <div class="metric-label">Ground speed</div>
          <div class="metric-value lg num">{U(c.speed_mps, 2, 'm/s')}</div>
        </div>
        <div>
          <div class="metric-label">Wheels left / right</div>
          <div class="metric-value lg num">
            {fmt(c.left_rpm, 0)} / {fmt(c.right_rpm, 0)}
            <span class="u"> rpm</span>
          </div>
        </div>
      </div>
      <dl class="kv">
        <dt class="grp">Guidance</dt>
        <dd class="strip-cell">
          <LineStrip line={c.line} />
        </dd>
        <dt>Line</dt>
        <dd>
          <StatusLabel status={lineSt}>{lineText}</StatusLabel>
        </dd>
        <dt>Range ahead</dt>
        <dd class="num">{c.range_m == null ? DASH : c.range_m >= 3.99 ? 'beyond 4 m' : U(c.range_m, 2, 'm')}</dd>
        <dt>Stopping distance</dt>
        <dd class="num">{U(c.stop_distance_m, 2, 'm')}</dd>
        <dt>Obstacle governor</dt>
        <dd>
          <StatusLabel status={obsSt}>
            {c.range_fallback ? 'range unusable, slow cap' : c.obstacle_hold ? 'holding' : obsLimits ? `cap ${fmt(c.obstacle_cap_rpm, 0)} rpm` : 'path clear'}
          </StatusLabel>
        </dd>
        <dt class="grp">Motion</dt>
        <dt>Forward / steer demand</dt>
        <dd class="num">
          {fmt(c.forward_demand_rpm, 0)} / {fmtSigned(c.steer_rpm, 0)}
          <span class="u"> rpm</span>
        </dd>
        <dt>PWM left / right</dt>
        <dd class="num">
          {c.pwm_applied_left} / {c.pwm_applied_right}
        </dd>
        <dt class="t3">Odometer</dt>
        <dd class="num t3">{U(c.odometer_m, 0, 'm')}</dd>
        <dt class="grp">Power and links</dt>
        <dt>Motor battery</dt>
        <dd>
          <StatusLabel status={c.motor_no_power ? 'crit' : c.motor_timeout ? 'serious' : 'ok'}>
            {c.motor_no_power ? 'no power' : c.motor_timeout ? 'driver timed out' : c.vbat_v == null ? 'present' : U(c.vbat_v, 2, 'V')}
          </StatusLabel>
        </dd>
        <dt>Roadside weather unit</dt>
        <dd>
          <StatusLabel status={rwuSt}>{c.rwu.alive ? `alive, ${c.rwu.age_ms ?? DASH} ms` : c.rwu.frames ? 'stale' : 'not heard'}</StatusLabel>
        </dd>
        <dt class="t3">RWU frames · gaps · losses</dt>
        <dd class="num t3">
          {c.rwu.frames} · {c.rwu.seq_gaps} · {c.rwu.losses}
        </dd>
      </dl>
    </Section>
  );
}
