// Side-column panels of the live view. Each renders only what the runtime
// reported; missing values show an em dash, never a placeholder number.
import { useEffect, useRef, useState } from 'preact/hooks';
import type { EventT, Gateway, Mode, Telemetry } from '../types';
import {
  CHANNEL_LABEL, DASH, HAZARD_LABEL, HAZARD_STATUS, HEALTH_STATUS, MODE_LABEL, MODE_STATUS, UNIT_LABEL,
  fmt, fmtAgo, fmtClock, fmtDuration, fmtSigned, notFitted, riskWord, type Status,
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

function Meter({ value, max, status, label }: { value: number; max: number; status: Status; label: string }) {
  const pct = Math.max(0, Math.min(1, value / max)) * 100;
  return (
    <div class="meter" role="meter" aria-label={label} aria-valuemin={0} aria-valuemax={max} aria-valuenow={value}>
      <i class={`bg-${status}`} style={{ width: `${pct}%` }} />
    </div>
  );
}


// Supervisor state ladder, least to most restrictive. Degraded sits beside
// Restricted on the same rung (same speed cap, different cause: sensors
// rather than the road); E-stop is the hardware state.
const LADDER: Mode[][] = [['normal'], ['caution'], ['restricted', 'degraded'], ['severe'], ['safe_stop'], ['estop']];
const RUNG_NOTE: Partial<Record<Mode, string>> = { restricted: 'road', degraded: 'sensors' };
function ModeLadder({ active }: { active: Mode }) {
  return (
    <ol class="ladder" aria-label="Supervisor modes, least to most restrictive">
      {LADDER.map((rung) => (
        <li key={rung[0]} class="rung">
          {rung.map((x) => (
            <span key={x} class={x === active ? `on bg-${MODE_STATUS[x]}` : ''} aria-current={x === active ? 'step' : undefined}>
              {MODE_LABEL[x]}
              {rung.length > 1 && <span class="rung-note"> · {RUNG_NOTE[x]}</span>}
            </span>
          ))}
        </li>
      ))}
    </ol>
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
    // One duration format everywhere: "~589 s" reads as "about 9 min 49 s".
    .replace(/(~)?(\d+(?:\.\d+)?) s\b/g, (m, approx: string | undefined, n: string) => (Number(n) >= 90 ? `${approx ? 'about ' : ''}${fmtDuration(Number(n))}` : m))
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
    <Section title="Supervisor mode" aside={`since ${fmtClock(m.since)}`}>
      <div class={`mode-readout st-${ms === 'ok' ? 'plain' : ms}`}>
        <StatusIcon status={ms} size={16} />
        <span>{MODE_LABEL[m.active]}</span>
      </div>
      <dl class="kv compact">
        <dt>Set by</dt>
        <dd>{reasonText(m.reason)}</dd>
        {pending && (
          <>
            <dt>Pending</dt>
            <dd>{MODE_LABEL[m.pending]}</dd>
          </>
        )}
        {m.recovery_remaining_s > 0 && (
          <>
            <dt>Recovery hold</dt>
            <dd class="num">{m.recovery_remaining_s.toFixed(0)} s</dd>
          </>
        )}
      </dl>
      <ModeLadder active={m.active} />
    </Section>
  );
}

export function HazardPanel({ tm }: { tm: Telemetry }) {
  const h = tm.hazard;
  const hs = HAZARD_STATUS[h.class];
  return (
    <Section title="Road surface, inferred" aside={h.awareness_degraded ? <StatusLabel status="warn">reduced awareness</StatusLabel> : `recommends ${MODE_LABEL[h.recommended].toLowerCase()}`}>
      <div class={`mode-readout sm st-${hs === 'ok' ? 'plain' : hs}`}>
        <StatusIcon status={hs} size={14} />
        <span>{HAZARD_LABEL[h.class]}</span>
      </div>
      <p class="explain">{h.explanation ? tidy(h.explanation) : 'Waiting for the first sensor readings.'}</p>
      {h.icing_predicted && (
        <p class="callout st-serious">
          <StatusIcon status="serious" size={14} />
          Surface predicted to reach 0 °C in {fmtDuration(h.time_to_freeze_s)}
        </p>
      )}
      <div class="gauge-row">
        <div>
          <div class="metric-label">Risk index</div>
          <div class="metric-value num">
            {fmt(h.risk, 0)}
            <small> / 100 · {riskWord(h.risk)}</small>
          </div>
          <Meter value={h.risk} max={100} status={riskStatus(h.risk)} label={`Risk index ${fmt(h.risk, 0)} of 100, ${riskWord(h.risk)}`} />
        </div>
        <div>
          <div class="metric-label">Evidence confidence</div>
          <div class="metric-value num">
            {fmt(h.confidence * 100, 0)}
            <small> %</small>
          </div>
          <Meter value={h.confidence} max={1} status={h.confidence < 0.5 ? 'warn' : 'muted'} label={`Evidence confidence ${fmt(h.confidence * 100, 0)} %`} />
        </div>
      </div>
      {/* Fused surface, dew point and wetness are in the chart legends beside this. */}
      <dl class="kv">
        {h.surface_disagree && (
          <>
            <dt>Surface sensors</dt>
            <dd>
              <StatusLabel status="warn">disagree</StatusLabel>
            </dd>
          </>
        )}
        <dt>Surface trend</dt>
        <dd class="num">{h.trend_c_per_min == null ? DASH : `${fmtSigned(h.trend_c_per_min, 2)} °C/min`}</dd>
        <dt>Surface water</dt>
        <dd>{h.wet ? 'wet' : 'dry'}</dd>
        <dt title="Inferred from the conductivity collapse at or below 0.5 °C; a plateau near 0 °C is supporting evidence">Film state</dt>
        <dd>
          {h.freeze_observed ? (
            <StatusLabel status="crit">
              frozen (−{fmt((h.conductivity_drop ?? 0) * 100, 0)}%{h.freeze_plateau ? ', plateau' : ''})
            </StatusLabel>
          ) : h.wet ? 'liquid' : 'none detected'}
        </dd>
      </dl>
    </Section>
  );
}

/** Corrections and penalties behind the surface estimate and the envelope (Diagnostics). */
export function SurfaceDetailPanel({ tm }: { tm: Telemetry }) {
  const h = tm.hazard;
  const e = tm.envelope;
  return (
    <Section title="Surface estimate and envelope detail">
      <dl class="kv">
        <dt title="Correction applied to the infrared thermometer for the surface's emissivity">IR emissivity correction</dt>
        <dd class="num">{h.ir_correction_c == null ? DASH : `${fmtSigned(h.ir_correction_c, 2)} °C`}</dd>
        <dt title="Compensation for the contact probe's thermal lag behind the real surface">Contact probe lag correction</dt>
        <dd class="num">{h.lag_comp_c == null ? DASH : `${fmtSigned(h.lag_comp_c, 2)} °C`}</dd>
        {e && (
          <>
            <dt>Friction assumed (μ) now</dt>
            <dd class="num">{fmt(e.mu_now, 2)}</dd>
            <dt title="Speed-scale penalties for the predicted surface ahead and for uncertainty in the estimate">Look-ahead / uncertainty penalty</dt>
            <dd class="num">
              {fmt(e.lookahead_penalty, 2)} / {fmt(e.uncertainty_penalty, 2)}
            </dd>
          </>
        )}
      </dl>
      <p class="note">μ is an assumption per surface class, not a measurement.</p>
    </Section>
  );
}

const PROV_TEXT: Record<string, string> = { measured: 'measured', derived: 'derived', forecast: 'forecast', system: 'system' };

export function FactorsPanel({ tm }: { tm: Telemetry }) {
  const h = tm.hazard;
  return (
    <Section title="Risk contributors" aside="points add up to the risk index">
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
              <tr key={f.code} class={f.contribution > 0 ? '' : 'zero'}>
                <td title={`${f.code} · ${f.provenance}`}>
                  {tidy(f.label)} <span class="prov">{PROV_TEXT[f.provenance] ?? f.provenance}</span>
                </td>
                <td class="r num">
                  {fmt(f.value, Math.abs(f.value) < 10 ? 2 : 0)} {unitLabel(f.unit)}
                </td>
                <td class="r num pts">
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
      <p class="note">Hazards are inferred from temperature, moisture and trend. Nothing here measures friction.</p>
    </Section>
  );
}

// ------------------------------------------------------------------ vehicle
/** Drive output. On the car the speed control lives in the driving strip, so
 *  this panel is read-only detail (Diagnostics); other profiles keep the slider. */
export function VehiclePanel({ tm, readOnly, canSend }: { tm: Telemetry; readOnly: boolean; canSend: boolean }) {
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
    <Section title="Drive output" aside={`mode limit ${fmt(v.cap_rpm, 0)} rpm`}>
      {!tm.drive && (
        <div class="ctl-row">
          <label for="demand">Driver demand</label>
          <input id="demand" type="range" min={0} max={150} step={1} value={shown} disabled={readOnly || !canSend} onInput={(e) => onInput(Number((e.target as HTMLInputElement).value))} />
          <span class="num r">{shown.toFixed(0)} rpm</span>
        </div>
      )}
      <dl class="kv">
        <dt>Requested</dt>
        <dd class="num">{fmt(v.demand_rpm, 0, 'rpm')}</dd>
        <dt title="After the mode and weather limits and the slew-rate limit">Setpoint</dt>
        <dd class="num">{fmt(v.setpoint_rpm, 1, 'rpm')}</dd>
        <dt>Measured wheel speed</dt>
        <dd class="num">{fmt(v.measured_rpm, 1, 'rpm')}</dd>
        <dt title="Pulse-width-modulation duty sent to the motor driver, 0–255">PWM commanded / applied</dt>
        <dd class="num">
          {v.pwm_cmd} / {v.pwm_applied}
        </dd>
        <dt title="From the driver's current-sense output">Motor current</dt>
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
        <dt title="The motor-controller microcontroller's watchdog stops the wheels if commands stop arriving">Motor-controller watchdog</dt>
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
  const fitted = tm.channels.filter((c) => !notFitted(c));
  const healthy = fitted.filter((c) => c.health === 'ok').length;
  return (
    <Section title="Sensor channels" aside={healthy === fitted.length ? `all ${healthy} healthy` : `${healthy} of ${fitted.length} healthy`}>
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
                  <StatusLabel status={notFitted(c) ? 'muted' : st}>{notFitted(c) ? 'not fitted' : c.health}</StatusLabel>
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

/** `estop`: the simulated E-stop, shown here only when there is no driving strip to carry it. */
export function SimPanel({ canSend, estop }: { canSend: boolean; estop?: { pressed: boolean } }) {
  const [vals, setVals] = useState<Record<string, number>>(() => Object.fromEntries(ENV.map((e) => [e.key, e.def])));
  const [ramp, setRamp] = useState(60);
  const [target, setTarget] = useState('ir');
  const [kind, setKind] = useState('stale');
  const [dur, setDur] = useState(10);
  return (
    <Section title="Simulation controls" aside="simulated world only">
      <h3 class="sub-title">Weather</h3>
      {ENV.map((e) => (
        <div class="ctl-row" key={e.key}>
          <label for={`env-${e.key}`}>{e.label}</label>
          <input id={`env-${e.key}`} type="range" min={e.min} max={e.max} step={e.step} value={vals[e.key]} onInput={(ev) => setVals({ ...vals, [e.key]: Number((ev.target as HTMLInputElement).value) })} />
          <span class="num r">{vals[e.key].toFixed(e.step < 1 ? (e.step < 0.1 ? 2 : 1) : 0)}</span>
        </div>
      ))}
      <div class="btn-row">
        <button class="btn" disabled={!canSend} onClick={() => ENV.forEach((e) => store.send({ cmd: 'sim_set', key: e.key, value: vals[e.key] }))}>
          Apply now
        </button>
        <button class="btn" disabled={!canSend} onClick={() => ENV.forEach((e) => store.send({ cmd: 'sim_set', key: e.key, value: vals[e.key], ramp_s: ramp }))}>
          Ramp over
        </button>
        <select class="btn" value={ramp} onChange={(e) => setRamp(Number((e.target as HTMLSelectElement).value))} aria-label="Ramp duration">
          {[30, 60, 120, 300].map((s) => (
            <option value={s}>{s} s</option>
          ))}
        </select>
      </div>
      <h3 class="sub-title">Fault injection</h3>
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
        <button class="btn" disabled={!canSend} onClick={() => store.send({ cmd: 'fault', target, kind, duration_s: dur, value: kind === 'offset' ? 4 : 0 })}>
          Inject fault
        </button>
        <button class="btn" disabled={!canSend} onClick={() => store.send({ cmd: 'clear_fault', target: 'all' })}>
          Clear all faults
        </button>
      </div>
      {estop ? (
        <div class="btn-row">
          <button class="btn danger" disabled={!canSend} aria-pressed={estop.pressed} onClick={() => store.send({ cmd: 'estop', on: !estop.pressed })}>
            {estop.pressed ? 'Release simulated E-stop' : 'Simulated E-stop'}
          </button>
        </div>
      ) : (
        <p class="note">The simulated E-stop is in the driving strip, next to Stop.</p>
      )}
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
    <Section title="Speed envelope" aside={e ? (e.enabled ? `${e.policy} policy` : 'envelope off') : 'mode limit'}>
      <div class="readout-row">
        <div>
          <div class="metric-label">{e?.enabled ? 'Weather limit' : 'Mode limit'}</div>
          <div class="metric-value lg num">
            {fmt(cap, 0)}
            <small> rpm</small>
          </div>
        </div>
        <div>
          <div class="metric-label">Permitted now</div>
          <div class={`metric-value lg num${stopped ? ' st-crit' : ''}`}>
            {d ? Math.round(stopped ? 0 : d.permitted_rpm) : fmt(v.setpoint_rpm, 0)}
            <small> rpm</small>
          </div>
        </div>
      </div>
      {e && <Meter value={e.speed_scale} max={1} status={st} label={`Weather limit at ${fmt(e.speed_scale * 100, 0)} % of full speed`} />}
      {e && (
        <dl class="kv">
          <dt>Driven by</dt>
          <dd>
            <StatusLabel status={st}>{DRIVER_LABEL[e.driver] ?? e.driver}</StatusLabel>
          </dd>
          <dt>Friction assumed (μ)</dt>
          <dd class="num">{fmt(e.mu_assumed, 2)}</dd>
          <dt>Acceleration limit</dt>
          <dd class="num">{fmt(e.accel_rpm_s, 0, 'rpm/s')}</dd>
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

/** The car's guidance and safety readouts. `detail` adds the engineering rows (Diagnostics). */
export function CarPanel({ tm, detail }: { tm: Telemetry; detail?: boolean }) {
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
    <Section title={detail ? 'Vehicle detail' : 'Vehicle'} aside={`limited by ${limiter}`}>
      <LineStrip line={c.line} />
      <dl class="kv">
        <dt>Line</dt>
        <dd>
          <StatusLabel status={lineSt}>{lineText}</StatusLabel>
        </dd>
        <dt title="Time-of-flight distance sensor at the front of the car; it reads up to 4 m">Range ahead</dt>
        <dd class="num">{c.range_m == null ? DASH : c.range_m >= 3.99 ? 'beyond 4 m' : fmt(c.range_m, 2, 'm')}</dd>
        <dt>Stopping distance</dt>
        <dd class="num">{fmt(c.stop_distance_m, 2, 'm')}</dd>
        <dt>Obstacle governor</dt>
        <dd>
          <StatusLabel status={obsSt}>
            {c.range_fallback ? 'range unusable, slow cap' : c.obstacle_hold ? 'holding' : obsLimits ? `cap ${fmt(c.obstacle_cap_rpm, 0)} rpm` : 'path clear'}
          </StatusLabel>
        </dd>
        {detail && (
          <>
            <dt>Forward / steer</dt>
            <dd class="num">
              {fmt(c.forward_demand_rpm, 0)} / {fmtSigned(c.steer_rpm, 0)} rpm
            </dd>
          </>
        )}
        <dt>Wheels left / right</dt>
        <dd class="num">
          {fmt(c.left_rpm, 0)} / {fmt(c.right_rpm, 0)} rpm
        </dd>
        {detail && (
          <>
            <dt title="Pulse-width-modulation duty applied by the motor driver, 0–255">PWM left / right</dt>
            <dd class="num">
              {c.pwm_applied_left} / {c.pwm_applied_right}
            </dd>
          </>
        )}
        <dt>Speed · odometer</dt>
        <dd class="num">
          {fmt(c.speed_mps, 2, 'm/s')} · {fmt(c.odometer_m, 0, 'm')}
        </dd>
        <dt>Motor battery</dt>
        <dd>
          <StatusLabel status={c.motor_no_power ? 'crit' : c.motor_timeout ? 'serious' : 'ok'}>
            {c.motor_no_power ? 'no power' : c.motor_timeout ? 'driver timed out' : c.vbat_v == null ? 'present' : fmt(c.vbat_v, 2, 'V')}
          </StatusLabel>
        </dd>
        <dt>Roadside weather unit</dt>
        <dd>
          <StatusLabel status={rwuSt}>{c.rwu.alive ? `alive, ${c.rwu.age_ms ?? DASH} ms` : c.rwu.frames ? 'stale' : 'not heard'}</StatusLabel>
        </dd>
        {detail && (
          <>
            <dt title="Roadside weather unit: frames received, sequence gaps, link losses">Roadside unit frames · gaps · losses</dt>
            <dd class="num">
              {c.rwu.frames} · {c.rwu.seq_gaps} · {c.rwu.losses}
            </dd>
          </>
        )}
      </dl>
    </Section>
  );
}
