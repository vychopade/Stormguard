// Annunciator strip and alarm banners. Everything here is derived from the
// last telemetry and the connection state; nothing is inferred beyond it.
// Nominal cells stay neutral grey; a cell takes a status colour only when it
// needs attention, always with a glyph and words (docs/DESIGN_SYSTEM.md).
import type { State } from '../store';
import type { Telemetry } from '../types';
import { HAZARD_LABEL, HAZARD_STATUS, HEALTH_STATUS, MODE_LABEL, MODE_STATUS, fmtClock, type Status } from '../util';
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
}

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
  const frozen = tm ? ` Values on screen are frozen at t ${fmtClock(tm.t)}.` : '';
  if (link === 'bridge_down') out.push({ status: 'crit', title: 'Console disconnected', detail: `Bridge unreachable, retrying every second.${frozen}` });
  else if (link === 'runtime_down') out.push({ status: 'crit', title: 'Controller disconnected', detail: `Bridge is up but the control runtime at ${s.gateway!.runtime} is not connected.${frozen}` });
  else if (link === 'stale') out.push({ status: 'warn', title: 'Telemetry stale', detail: `No telemetry for ${((now - s.lastMessageAt) / 1000).toFixed(0)} s.${frozen}` });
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
  return out;
}

interface Cell {
  label: string;
  value: string;
  status: Status; // 'ok'/'muted' render neutral
  fill?: boolean;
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
    { label: 'Road surface', value: HAZARD_LABEL[tm.hazard.class], status: HAZARD_STATUS[tm.hazard.class] },
  ];
  if (d) {
    const m = d.mode === 'auto' ? 'Line following' : d.mode === 'manual' ? 'Manual' : 'Stopped';
    out.push({ label: 'Drive', value: d.armed ? `${m} · armed` : `${m} · disarmed`, status: d.armed ? 'ok' : LATCH_FAULTS[d.latch] ? 'serious' : 'muted' });
  }
  out.push({ label: 'E-stop', value: v.estop ? 'Pressed' : 'Released', status: v.estop ? 'crit' : 'ok', fill: v.estop });
  out.push({ label: 'MCU link', value: v.mcu_failsafe ? 'Failsafe' : tm.link.alive ? `OK ${tm.link.age_ms ?? '—'} ms` : 'Lost', status: v.mcu_failsafe || !tm.link.alive ? 'crit' : 'ok' });
  out.push({ label: 'Motor driver', value: v.driver_fault ? 'Fault' : tm.car?.motor_no_power ? 'No power' : 'OK', status: v.driver_fault ? 'crit' : tm.car?.motor_no_power ? 'serious' : 'ok' });
  if (tm.car) out.push({ label: 'Roadside unit', value: tm.car.rwu.alive ? `OK ${tm.car.rwu.age_ms ?? '—'} ms` : tm.car.rwu.frames ? 'Stale' : 'Not heard', status: tm.car.rwu.alive ? 'ok' : 'warn' });
  const worst = tm.channels.reduce<Status>((w, c) => {
    const st = HEALTH_STATUS[c.health];
    const rank: Status[] = ['ok', 'muted', 'warn', 'serious', 'crit'];
    return rank.indexOf(st) > rank.indexOf(w) ? st : w;
  }, 'ok');
  const healthy = tm.channels.filter((c) => c.health === 'ok').length;
  out.push({ label: 'Sensors', value: `${healthy}/${tm.channels.length} OK`, status: worst === 'muted' ? 'ok' : worst });
  out.push(telem);
  const T = tm.timing;
  out.push({ label: 'RT loop', value: T.measured ? (T.deadline_misses ? `${T.deadline_misses} misses` : '0 misses') : 'Not measured', status: T.measured && T.deadline_misses ? 'warn' : 'ok' });
  return out;
}

// Primary cells read first and get more width and a larger value.
const PRIMARY = new Set(['Supervisor', 'Road surface', 'Drive', 'E-stop']);

export function Annunciator({ s, now }: { s: State; now: number }) {
  return (
    <div class={`annunciator${linkState(s, now) !== 'ok' && s.latest ? ' frozen' : ''}`} role="status" aria-label="System status">
      {cells(s.latest, s, now).map((c) => {
        const alert = c.status !== 'ok' && c.status !== 'muted';
        const pri = PRIMARY.has(c.label);
        return (
          <div key={c.label} class={`ann${pri ? ' pri' : ''}${c.label === 'Telemetry' ? ' telem' : ''}${alert ? ` alert st-${c.status}` : ''}${c.fill ? ` fill bg-${c.status}` : ''}`}>
            <span class="ann-label">{c.label}</span>
            <span class="ann-value">
              {alert && <StatusIcon status={c.status} />}
              {c.value}
            </span>
          </div>
        );
      })}
    </div>
  );
}

export function AlarmBanner({ list }: { list: Alarm[] }) {
  if (!list.length) return null;
  const [first, ...rest] = list;
  return (
    <div class={`banner ${first.status}${first.solid ? ' solid' : ''}`} role="alert">
      <StatusIcon status={first.status} size={14} />
      <strong>{first.title}.</strong>
      <span>{first.detail}</span>
      {rest.length > 0 && (
        <span class="more" title={rest.map((a) => `${a.title}: ${a.detail}`).join('\n')}>
          +{rest.length} more: {rest.map((a) => a.title).join(', ')}
        </span>
      )}
    </div>
  );
}
