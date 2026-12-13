// Annunciator strip and alarm banners. Everything here is derived from the
// last telemetry and the connection state; nothing is inferred beyond it.
// Nominal cells stay neutral grey; a cell takes a status colour only when it
// needs attention, always with a glyph and words (docs/DESIGN_SYSTEM.md).
import { useState } from 'preact/hooks';
import type { State } from '../store';
import type { Telemetry } from '../types';
import { HAZARD_LABEL, HAZARD_STATUS, HEALTH_STATUS, MODE_LABEL, MODE_STATUS, fmt, fmtClock, fmtDuration, notFitted, type Status } from '../util';
import { StatusIcon } from './StatusIcon';

export type Link = 'ok' | 'stale' | 'runtime_down' | 'bridge_down';

export function linkState(s: State, now: number): Link {
  if (!s.connected) return 'bridge_down';
  if (s.latest && s.gateway && !s.gateway.runtime_connected) return 'runtime_down';
  if (s.latest && now - s.lastMessageAt > 2000) return 'stale';
  return 'ok';
}

export interface Alarm {
  status: Status;
  title: string;
  detail: string;
  solid?: boolean;
  advisory?: boolean; // the car is handling it; nothing for the operator to do
}

const RANK: Record<Status, number> = { crit: 4, serious: 3, warn: 2, muted: 1, ok: 0 };

const LATCH_FAULTS: Record<string, string> = {
  estop: 'emergency stop',
  link_loss: 'motor-controller link lost',
  driver_fault: 'motor driver fault',
  line_lost: 'line lost and not found again',
  operator_lost: 'console stopped sending manual commands',
};

/** Active alarms, most severe first. */
export function alarms(s: State, now: number): Alarm[] {
  const out: Alarm[] = [];
  const tm = s.latest;
  const link = linkState(s, now);
  const frozen = tm ? ` Values on screen are frozen at run time ${fmtClock(tm.t)}.` : '';
  if (link === 'bridge_down') out.push({ status: 'crit', title: 'Console disconnected', detail: `Bridge unreachable, retrying every second.${frozen}` });
  else if (link === 'runtime_down') out.push({ status: 'crit', title: 'Controller disconnected', detail: `Bridge is up but the control runtime at ${s.gateway!.runtime} is not connected.${frozen}` });
  // Static text: an alert that re-announces every second helps nobody. The
  // Telemetry cell counts the seconds.
  else if (link === 'stale') out.push({ status: 'warn', title: 'Telemetry stale', detail: `No telemetry for more than 2 s.${frozen}` });
  if (!tm) return out;
  const v = tm.vehicle;
  if (v.estop) out.push({ status: 'crit', solid: true, title: 'Emergency stop', detail: 'E-stop pressed: motor supply cut and the car latched stopped. Release it, then Arm and select a mode.' });
  if (v.mcu_failsafe) out.push({ status: 'crit', title: 'MCU failsafe', detail: 'The motor controller has disabled the motors.' });
  else if (!tm.link.alive) out.push({ status: 'crit', title: 'MCU link lost', detail: `No frames from the motor controller (${tm.link.losses} losses so far).` });
  if (v.driver_fault) out.push({ status: 'crit', title: 'Motor driver fault', detail: 'The driver reports a fault; motors disabled.' });
  if (tm.car?.motor_no_power) out.push({ status: 'serious', title: 'No motor power', detail: 'Motor battery absent or switched off.' });
  const d = tm.drive;
  if (d && !d.armed && LATCH_FAULTS[d.latch] && !(d.latch === 'estop' && v.estop))
    out.push({ status: 'serious', title: 'Stop latched', detail: `Last stop: ${LATCH_FAULTS[d.latch]}. Clear the cause, then Arm to drive again.` });
  if (tm.car && tm.car.line.lost) out.push({ status: 'serious', title: 'Line lost', detail: 'Line following cannot see the track.' });
  if (tm.car && !tm.car.rwu.alive) out.push({ status: 'warn', title: 'Roadside unit silent', detail: 'No weather frames: the envelope is running conservatively.' });
  const bad = tm.channels.filter((c) => c.health === 'invalid' || c.health === 'stale');
  if (bad.length) out.push({ status: 'warn', title: 'Sensor channel degraded', detail: bad.map((c) => `${c.id} ${c.health}`).join(', ') });
  // The weather story: say when the road made the car slow down, and why.
  const h = tm.hazard;
  const m = tm.mode.active;
  const roadRestricts = tm.mode.reason === 'hazard' && (m === 'restricted' || m === 'severe' || m === 'safe_stop');
  if (h.icing_predicted || roadRestricts) {
    const why = h.icing_predicted ? `Surface predicted to reach 0 °C in ${fmtDuration(h.time_to_freeze_s)}. ` : `${HAZARD_LABEL[h.class]} inferred on the road. `;
    const limit = d ? `Speed limited to ${fmt(d.permitted_rpm, 0)} rpm (${fmt(d.permitted_pct, 0)} % of full)` : tm.envelope?.enabled ? `Weather limit ${fmt(tm.envelope.cap_rpm, 0)} rpm` : 'Speed limited';
    out.push({
      status: MODE_STATUS[m] === 'crit' ? 'crit' : 'serious',
      advisory: true,
      title: h.icing_predicted ? `${MODE_LABEL[m]}: icing predicted` : `${MODE_LABEL[m]}: ${HAZARD_LABEL[h.class].toLowerCase()}`,
      detail: `${why}${limit}. No action needed: the envelope applies it automatically.`,
    });
  }
  // Most severe first; faults before advisories of the same severity.
  return out
    .map((a, i) => ({ a, i }))
    .sort((x, y) => RANK[y.a.status] - RANK[x.a.status] || Number(!!x.a.advisory) - Number(!!y.a.advisory) || x.i - y.i)
    .map((x) => x.a);
}

interface Cell {
  label: string;
  value: string;
  status: Status; // 'ok'/'muted' render neutral
  fill?: boolean;
  w?: number; // relative width, so the long values are never cut off
  hint?: string; // definition for abbreviations
}

function cells(tm: Telemetry | null, s: State, now: number): Cell[] {
  const link = linkState(s, now);
  const telem: Cell =
    link === 'bridge_down'
      ? { label: 'Telemetry', value: 'No bridge', status: 'crit' }
      : link === 'runtime_down'
        ? { label: 'Telemetry', value: 'No controller', status: 'crit' }
        : link === 'stale'
          ? { label: 'Telemetry', value: `Stale ${((now - s.lastMessageAt) / 1000).toFixed(0)} s`, status: 'warn' }
          : { label: 'Telemetry', value: tm ? 'Live' : 'Waiting', status: tm ? 'ok' : 'muted' };
  if (!tm) return [telem];
  const v = tm.vehicle;
  const d = tm.drive;
  const out: Cell[] = [
    { label: 'Supervisor', value: MODE_LABEL[tm.mode.active], status: MODE_STATUS[tm.mode.active] },
    {
      label: 'Road surface',
      value: tm.hazard.icing_predicted ? `${HAZARD_LABEL[tm.hazard.class]} · 0 °C in ${fmtDuration(tm.hazard.time_to_freeze_s)}` : HAZARD_LABEL[tm.hazard.class],
      status: tm.hazard.icing_predicted && HAZARD_STATUS[tm.hazard.class] !== 'crit' ? 'serious' : HAZARD_STATUS[tm.hazard.class],
      w: tm.hazard.icing_predicted ? 1.9 : 1.2,
    },
  ];
  if (d) {
    // Armed state first: it is the word that matters most here.
    const m = d.mode === 'auto' ? 'line following' : d.mode === 'manual' ? 'manual' : 'stopped';
    out.push({ label: 'Drive', value: `${d.armed ? 'Armed' : 'Disarmed'} · ${m}`, status: d.armed ? 'ok' : LATCH_FAULTS[d.latch] ? 'serious' : 'muted', w: 1.6 });
  }
  out.push({ label: 'E-stop', value: v.estop ? 'Pressed' : 'Released', status: v.estop ? 'crit' : 'ok', fill: v.estop, w: 0.8 });
  out.push({
    label: 'Motor-controller link',
    hint: 'Serial link to the microcontroller that drives the motors',
    value: v.mcu_failsafe ? 'Failsafe' : tm.link.alive ? `OK ${tm.link.age_ms ?? '—'} ms` : 'Lost',
    status: v.mcu_failsafe || !tm.link.alive ? 'crit' : 'ok',
    w: 1.15,
  });
  out.push({ label: 'Motor driver', value: v.driver_fault ? 'Fault' : tm.car?.motor_no_power ? 'No power' : 'OK', status: v.driver_fault ? 'crit' : tm.car?.motor_no_power ? 'serious' : 'ok' });
  if (tm.car) out.push({ label: 'Roadside unit', value: tm.car.rwu.alive ? `OK ${tm.car.rwu.age_ms ?? '—'} ms` : tm.car.rwu.frames ? 'Stale' : 'Not heard', status: tm.car.rwu.alive ? 'ok' : 'warn' });
  const fitted = tm.channels.filter((c) => !notFitted(c));
  const worst = fitted.reduce<Status>((w, c) => {
    const st = HEALTH_STATUS[c.health];
    const rank: Status[] = ['ok', 'muted', 'warn', 'serious', 'crit'];
    return rank.indexOf(st) > rank.indexOf(w) ? st : w;
  }, 'ok');
  const healthy = fitted.filter((c) => c.health === 'ok').length;
  out.push({ label: 'Sensors', value: `${healthy}/${fitted.length} OK`, status: worst === 'muted' ? 'ok' : worst });
  out.push(telem);
  const T = tm.timing;
  out.push({
    label: 'Real-time loop',
    hint: 'Deadline misses of the 50 Hz control loop; measured only on QNX',
    value: T.measured ? (T.deadline_misses ? `${T.deadline_misses} misses` : '0 misses') : 'Not measured',
    status: T.measured && T.deadline_misses ? 'warn' : 'ok',
  });
  return out;
}

const STATUS_WORD: Record<Status, string> = { ok: 'OK', muted: 'OK', warn: 'warning', serious: 'serious', crit: 'critical' };

export function Annunciator({ s, now }: { s: State; now: number }) {
  const list = cells(s.latest, s, now);
  // Screen readers hear status changes only, not every changing number: the
  // text below changes when a cell's status does.
  const changes = list
    .filter((c) => c.status !== 'ok' && c.status !== 'muted')
    .map((c) => `${c.label}: ${STATUS_WORD[c.status]}`)
    .join('. ');
  return (
    <>
      <div
        class={`annunciator${linkState(s, now) !== 'ok' && s.latest ? ' frozen' : ''}`}
        aria-label="System status"
        role="group"
        style={{ gridTemplateColumns: list.map((c) => `minmax(0, ${c.w ?? 1}fr)`).join(' ') }}
      >
        {list.map((c) => {
          const alert = c.status !== 'ok' && c.status !== 'muted';
          return (
            <div key={c.label} class={`ann${c.label === 'Telemetry' ? ' telem' : ''}${(c.w ?? 1) > 1.5 ? ' wide' : ''}${alert ? ` alert st-${c.status}` : ''}${c.fill ? ` fill bg-${c.status}` : ''}`} title={c.hint}>
              <span class="ann-label">{c.label}</span>
              <span class="ann-value">
                {alert && <StatusIcon status={c.status} />}
                <span class="ann-text">{c.value}</span>
              </span>
            </div>
          );
        })}
      </div>
      <div class="sr" aria-live="polite">
        {changes ? `Attention: ${changes}.` : 'All systems normal.'}
      </div>
    </>
  );
}

export function AlarmBanner({ list }: { list: Alarm[] }) {
  const [open, setOpen] = useState(false);
  if (!list.length) return null;
  const [first, ...rest] = list;
  return (
    <div class={`banner-wrap${open ? ' open' : ''}`}>
      <div class={`banner ${first.status}${first.solid ? ' solid' : ''}${first.advisory ? ' advisory' : ''}`}>
        <StatusIcon status={first.status} size={16} />
        {/* Only the title is the live alert: the detail can hold a countdown. */}
        <div class="banner-text">
          <strong role="alert">{first.title}.</strong> <span>{first.detail}</span>
        </div>
        {rest.length > 0 && (
          <button class="more" aria-expanded={open} onClick={() => setOpen(!open)}>
            {open ? 'Hide' : `+${rest.length} more`}
            {!open && <span class="more-list">: {rest.map((a) => a.title).join(', ')}</span>}
          </button>
        )}
      </div>
      {open &&
        rest.map((a) => (
          <div key={a.title} class={`banner sub ${a.status}`}>
            <StatusIcon status={a.status} size={14} />
            <div class="banner-text">
              <strong>{a.title}.</strong> <span>{a.detail}</span>
            </div>
          </div>
        ))}
    </div>
  );
}
