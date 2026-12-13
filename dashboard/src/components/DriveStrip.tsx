// Operator controls for the car: stop, operating mode, arming, the speed
// request for the active mode, and manual driving by keyboard (WASD or
// arrows), the on-screen pad or a gamepad.
//
// Safety lives in the controller, not here (core/src/operator.cpp): it
// starts STOPPED and disarmed, refuses MANUAL/AUTO until armed, zeroes the
// request 300 ms after the last manual command (dead-man) and disarms after
// 1.5 s. This strip only streams what the operator is holding, at 20 Hz,
// while the car is in MANUAL; releasing every key or losing focus streams
// zeros, and closing the page stops the stream (the bridge also zeroes it).
// Space or Esc selects Stopped in every mode.
import { useEffect, useRef, useState } from 'preact/hooks';
import type { Drive, DriveMode, Telemetry } from '../types';
import { store } from '../store';
import { StatusIcon } from './StatusIcon';
import { tidy } from './panels';

const MODES: { id: DriveMode; label: string }[] = [
  { id: 'stopped', label: 'Stopped' },
  { id: 'manual', label: 'Manual' },
  { id: 'auto', label: 'Line following' },
];
const MODE_WORD: Record<DriveMode, string> = { stopped: 'stopped', manual: 'manual', auto: 'line following' };

const LATCH_TEXT: Record<string, string> = {
  none: 'disarmed by the operator',
  startup: 'controller started',
  estop: 'emergency stop',
  link_loss: 'motor-controller link lost',
  driver_fault: 'motor driver fault',
  line_lost: 'line lost and not found again',
  operator_lost: 'console stopped sending',
};

type Keys = { f: boolean; b: boolean; l: boolean; r: boolean };
const NONE: Keys = { f: false, b: false, l: false, r: false };
const KEYMAP: Record<string, keyof Keys> = {
  KeyW: 'f', ArrowUp: 'f', KeyS: 'b', ArrowDown: 'b', KeyA: 'l', ArrowLeft: 'l', KeyD: 'r', ArrowRight: 'r',
};

function typing(e: KeyboardEvent) {
  const t = e.target as HTMLElement | null;
  return !!t && (t.tagName === 'INPUT' || t.tagName === 'SELECT' || t.tagName === 'TEXTAREA');
}

/** Gamepad: left stick drives, but only while a trigger or shoulder button is held (dead-man). */
function readPad(): { throttle: number; turn: number; held: boolean; name: string } | null {
  const pads = typeof navigator !== 'undefined' && navigator.getGamepads ? navigator.getGamepads() : [];
  for (const p of pads) {
    if (!p || !p.connected) continue;
    const dz = (v: number) => (Math.abs(v) < 0.15 ? 0 : v);
    const held = [4, 5, 6, 7].some((i) => p.buttons[i]?.pressed);
    return { throttle: -dz(p.axes[1] ?? 0), turn: dz(p.axes[0] ?? 0), held, name: p.id.split('(')[0].trim() };
  }
  return null;
}

/** A command waiting for telemetry to confirm it. */
interface Ack {
  label: string;
  done: (d: Drive) => boolean;
  at: number;
  failed?: string;
}

const Chevron = ({ dir }: { dir: 'up' | 'down' | 'left' | 'right' }) => {
  const rot = { up: 0, right: 90, down: 180, left: 270 }[dir];
  return (
    <svg width="14" height="14" viewBox="0 0 14 14" aria-hidden="true" style={{ transform: `rotate(${rot}deg)` }}>
      <path d="M3 9l4-4 4 4" fill="none" stroke="currentColor" stroke-width="2" />
    </svg>
  );
};

export function DriveStrip({ tm, readOnly, canSend }: { tm: Telemetry; readOnly: boolean; canSend: boolean }) {
  const d = tm.drive as Drive;
  const v = tm.vehicle;
  const live = canSend && !readOnly;
  const [keys, setKeys] = useState<Keys>(NONE);
  const [speed, setSpeed] = useState(0.5);
  const [pad, setPad] = useState<string | null>(null);
  const [ack, setAck] = useState<Ack | null>(null);
  const [demand, setDemand] = useState<number | null>(null);
  const demandTimer = useRef<number | undefined>(undefined);
  const held = useRef<Keys>(NONE);
  const maxRpm = useRef<number | null>(null);
  const latest = useRef(d);
  latest.current = d;
  const manual = d.mode === 'manual';
  const sim = tm.source === 'simulation';

  // Full-speed rpm, derived from the controller's own requested rpm and %.
  if (d.requested_pct > 1 && d.requested_rpm > 0) maxRpm.current = (d.requested_rpm * 100) / d.requested_pct;
  const fullRpm = maxRpm.current;

  const setHeld = (k: Keys) => {
    held.current = k;
    setKeys(k);
  };

  const command = (cmd: Record<string, string | number | boolean>, label: string, done: (x: Drive) => boolean) => {
    if (!store.send(cmd)) {
      setAck({ label, done: () => false, at: performance.now(), failed: 'not sent: the console is not connected' });
      return;
    }
    setAck({ label, done, at: performance.now() });
  };
  const stop = () => command({ cmd: 'drive_mode', mode: 'stopped' }, 'stop', (x) => x.mode === 'stopped');

  // Confirmation comes from telemetry; after 2 s without it, say so.
  useEffect(() => {
    if (ack && !ack.failed && ack.done(d)) setAck(null);
  });
  useEffect(() => {
    if (!ack || ack.failed) return;
    const id = window.setTimeout(() => {
      const x = latest.current;
      setAck((a) => (a && a.at === ack.at && !a.failed && !a.done(x) ? { ...a, failed: `not applied: the controller is still ${x.armed ? 'armed' : 'disarmed'}, ${MODE_WORD[x.mode]}` } : a));
    }, 2000);
    return () => window.clearTimeout(id);
  }, [ack?.at]);
  useEffect(() => {
    if (!ack?.failed) return;
    const id = window.setTimeout(() => setAck(null), 6000);
    return () => window.clearTimeout(id);
  }, [ack?.failed]);

  // Space or Esc stops the car in every mode, unless the operator is typing.
  useEffect(() => {
    if (!live) return;
    const down = (e: KeyboardEvent) => {
      if (typing(e) || e.repeat || e.ctrlKey || e.metaKey || e.altKey) return;
      if (e.code === 'Space' || e.code === 'Escape') {
        e.preventDefault();
        setHeld(NONE);
        stop();
      }
    };
    window.addEventListener('keydown', down);
    return () => window.removeEventListener('keydown', down);
  }, [live]);

  // Driving keys, only while in MANUAL and not typing in a field.
  useEffect(() => {
    if (!manual || !live) {
      setHeld(NONE);
      return;
    }
    const down = (e: KeyboardEvent) => {
      if (typing(e)) return;
      const k = KEYMAP[e.code];
      if (!k) return;
      e.preventDefault();
      if (!held.current[k]) setHeld({ ...held.current, [k]: true });
    };
    const up = (e: KeyboardEvent) => {
      const k = KEYMAP[e.code];
      if (k && held.current[k]) setHeld({ ...held.current, [k]: false });
    };
    const release = () => setHeld(NONE);
    window.addEventListener('keydown', down);
    window.addEventListener('keyup', up);
    window.addEventListener('blur', release);
    document.addEventListener('visibilitychange', release);
    return () => {
      window.removeEventListener('keydown', down);
      window.removeEventListener('keyup', up);
      window.removeEventListener('blur', release);
      document.removeEventListener('visibilitychange', release);
    };
  }, [manual, live]);

  // The 20 Hz command stream (MANUAL only).
  useEffect(() => {
    if (!manual || !live) return;
    const id = window.setInterval(() => {
      const k = held.current;
      let throttle = (k.f ? 1 : 0) - (k.b ? 1 : 0);
      let turn = (k.r ? 1 : 0) - (k.l ? 1 : 0);
      const g = readPad();
      setPad(g ? g.name || 'gamepad' : null);
      if (g && g.held && (g.throttle !== 0 || g.turn !== 0)) {
        throttle = g.throttle;
        turn = g.turn;
      }
      if (document.hidden) throttle = turn = 0;
      store.send({ cmd: 'manual', throttle: +throttle.toFixed(2), turn: +turn.toFixed(2), speed });
    }, 50);
    return () => window.clearInterval(id);
  }, [manual, live, speed]);

  // Line-following speed: the controller's demand, sent after the slider settles.
  const shownDemand = demand ?? v.demand_rpm;
  useEffect(() => {
    if (demand != null && Math.abs(v.demand_rpm - demand) < 0.5) setDemand(null);
  }, [v.demand_rpm]);
  const onDemand = (x: number) => {
    setDemand(x);
    clearTimeout(demandTimer.current);
    demandTimer.current = window.setTimeout(() => store.send({ cmd: 'set_demand', rpm: x }), 80);
  };

  const press = (k: keyof Keys, on: boolean) => setHeld({ ...held.current, [k]: on });
  const padBtn = (k: keyof Keys, label: string, dir: 'up' | 'down' | 'left' | 'right') => (
    <button
      class={`pad-btn pad-${k}`}
      aria-label={label}
      aria-pressed={keys[k]}
      disabled={!manual || !live}
      onPointerDown={(e) => {
        (e.currentTarget as HTMLElement).setPointerCapture(e.pointerId);
        press(k, true);
      }}
      onPointerUp={() => press(k, false)}
      onPointerCancel={() => press(k, false)}
      onLostPointerCapture={() => press(k, false)}
    >
      <Chevron dir={dir} />
    </button>
  );

  // Radio group with arrow-key movement (except in Manual, where arrows drive).
  const modeEnabled = (m: DriveMode) => live && (m === 'stopped' || d.armed);
  const onModeKey = (e: KeyboardEvent) => {
    if (manual || !['ArrowLeft', 'ArrowRight', 'ArrowUp', 'ArrowDown', 'Home', 'End'].includes(e.key)) return;
    e.preventDefault();
    e.stopPropagation();
    const enabled = MODES.filter((m) => modeEnabled(m.id));
    const i = enabled.findIndex((m) => m.id === d.mode);
    const next =
      e.key === 'Home' ? enabled[0] : e.key === 'End' ? enabled[enabled.length - 1] : enabled[(i + (e.key === 'ArrowLeft' || e.key === 'ArrowUp' ? -1 : 1) + enabled.length) % enabled.length];
    if (next && next.id !== d.mode) {
      command({ cmd: 'drive_mode', mode: next.id }, MODE_WORD[next.id], (x) => x.mode === next.id);
      (e.currentTarget as HTMLElement).querySelector<HTMLButtonElement>(`[data-mode="${next.id}"]`)?.focus();
    }
  };

  const state = !live
    ? readOnly
      ? 'Replay is read-only.'
      : 'Not connected: commands cannot be sent until telemetry is live again.'
    : d.armed
      ? d.mode === 'stopped'
        ? 'Armed. Choose Manual or Line following to drive.'
        : null
      : `Not armed. Last stop: ${LATCH_TEXT[d.latch] ?? d.latch.replace(/_/g, ' ')}.`;
  const restriction = d.restriction.replace(/^Requested \d+%\. Permitted \d+%\. Restriction: /, '').replace(/\.$/, '');
  const cause =
    d.binding === 'stopped' || !d.armed
      ? d.armed
        ? 'Stopped. Choose a mode to drive.'
        : 'Stopped and not armed: nothing will move.'
      : restriction === 'none'
        ? 'Nothing is restricting the request.'
        : `Restricted by ${tidy(restriction).replace(/\bmu\b/g, 'μ').replace(/m\/s2\b/g, 'm/s²')}.`;
  const limited = d.armed && d.binding !== 'stopped' && restriction !== 'none';

  return (
    <section class="drive-strip" aria-label="Driving">
      <div class="drive-cmd">
        <div class="stop-col">
          <button class="stop-btn" disabled={!live} onClick={stop} aria-keyshortcuts="Space Escape">
            <span class="stop-word">Stop</span>
            <span class="stop-keys">Space or Esc</span>
          </button>
          {sim && (
            <button
              class="btn danger estop-btn"
              disabled={!live}
              aria-pressed={v.estop}
              onClick={() => command({ cmd: 'estop', on: !v.estop }, v.estop ? 'release E-stop' : 'E-stop', () => true)}
            >
              {v.estop ? 'Release simulated E-stop' : 'Simulated E-stop'}
            </button>
          )}
        </div>
        <div class="mode-col">
          <h2 class="strip-title">
            Driving
            {tm.car?.line.stand_test && <span class="st-warn"> · stand test: line taken as centred, wheels off the ground only</span>}
          </h2>
          <div class="seg-group" role="radiogroup" aria-label="Operating mode" onKeyDown={onModeKey}>
            {MODES.map((m) => {
              const on = d.mode === m.id;
              const waiting = ack && !ack.failed && ack.label === MODE_WORD[m.id];
              return (
                <button
                  key={m.id}
                  data-mode={m.id}
                  role="radio"
                  aria-checked={on}
                  tabIndex={on ? 0 : -1}
                  class={`seg-btn${on ? ' on' : ''}${waiting ? ' waiting' : ''}`}
                  disabled={!modeEnabled(m.id)}
                  onClick={() => !on && command({ cmd: 'drive_mode', mode: m.id }, MODE_WORD[m.id], (x) => x.mode === m.id)}
                >
                  {m.label}
                </button>
              );
            })}
          </div>
          <div class="arm-row">
            {d.armed ? (
              <button class="btn" disabled={!live} onClick={() => command({ cmd: 'disarm' }, 'disarm', (x) => !x.armed)}>
                Disarm
              </button>
            ) : (
              <button class="btn arm" disabled={!live} onClick={() => command({ cmd: 'arm' }, 'arm', (x) => x.armed)}>
                Arm
              </button>
            )}
            <span class={`arm-pill${d.armed ? ' armed' : ''}`}>{d.armed ? 'Armed' : 'Disarmed'}</span>
          </div>
          <p class="arm-state" aria-live="polite">
            {ack ? (
              ack.failed ? (
                <span class="st-warn health">
                  <StatusIcon status="warn" />
                  <span>
                    {ack.label[0].toUpperCase() + ack.label.slice(1)} {ack.failed}.
                  </span>
                </span>
              ) : (
                <span class="dim">Sent: {ack.label}. Waiting for the controller…</span>
              )
            ) : (
              state && (
                <span class={live && d.armed ? '' : 'st-warn health'}>
                  {!(live && d.armed) && <StatusIcon status="warn" />}
                  <span>{state}</span>
                </span>
              )
            )}
          </p>
        </div>
      </div>

      <div class={`drive-speed${manual ? ' is-manual' : ''}`}>
        {manual ? (
          <>
            <h2 class="strip-title">Manual · hold W A S D or the arrow keys</h2>
            <div class="manual-body">
              <div class="pad" role="group" aria-label="Direction pad">
                {padBtn('f', 'Forward', 'up')}
                {padBtn('l', 'Left', 'left')}
                {padBtn('r', 'Right', 'right')}
                {padBtn('b', 'Reverse', 'down')}
              </div>
              <div class="manual-side">
                <div class="ctl-row">
                  <label for="mspeed">Manual speed limit</label>
                  <input id="mspeed" type="range" min={0.1} max={1} step={0.05} value={speed} disabled={!live} onInput={(e) => setSpeed(Number((e.target as HTMLInputElement).value))} />
                  <span class="num r">{fullRpm ? `${Math.round(speed * fullRpm)} rpm` : `${Math.round(speed * 100)} %`}</span>
                </div>
                <p class="note">
                  {d.deadman_released
                    ? 'No commands arriving: the dead-man is holding the car still.'
                    : d.throttle === 0 && d.turn === 0
                      ? 'No key held: the car is holding still.'
                      : `Driving: throttle ${Math.round(d.throttle * 100)} %, turn ${Math.round(d.turn * 100)} %.`}
                  {pad && <> Gamepad: {pad}; hold a shoulder or trigger button to drive.</>}
                </p>
              </div>
            </div>
          </>
        ) : (
          <>
            <h2 class="strip-title">Line-following speed</h2>
            <div class="ctl-row wide">
              <label for="demand" class="sr">
                Line-following speed
              </label>
              <input
                id="demand"
                type="range"
                min={0}
                max={Math.round(fullRpm ?? 150)}
                step={1}
                value={shownDemand}
                disabled={!live}
                onInput={(e) => onDemand(Number((e.target as HTMLInputElement).value))}
              />
              <span class="num r">{shownDemand.toFixed(0)} rpm</span>
            </div>
            <p class="note">The weather limit, obstacle stop, E-stop and watchdogs apply in every mode, manual included.</p>
          </>
        )}
      </div>

      <div class="drive-limit">
        <h2 class="strip-title">Requested and permitted</h2>
        <div class="rp">
          <span class="rp-item">
            <span class="num">{Math.round(d.requested_rpm)}</span>
            <span class="rp-unit">rpm requested</span>
          </span>
          <span class="rp-item">
            <span class={`num strong${limited ? ' st-serious' : ''}`}>{Math.round(d.permitted_rpm)}</span>
            <span class="rp-unit">rpm permitted · {Math.round(d.permitted_pct)} % of full</span>
          </span>
        </div>
        <div class="rp-bar" role="meter" aria-valuemin={0} aria-valuemax={100} aria-valuenow={d.permitted_pct} aria-label={`Permitted ${Math.round(d.permitted_rpm)} rpm of ${Math.round(d.requested_rpm)} rpm requested`}>
          <i class="req" style={{ width: `${Math.min(100, d.requested_pct)}%` }} />
          <i class="perm" style={{ width: `${Math.min(100, d.permitted_pct)}%` }} />
        </div>
        <p class={`cause${limited ? ' limited' : ''}`}>{cause}</p>
      </div>
    </section>
  );
}
