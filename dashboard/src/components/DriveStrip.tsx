// Operator controls for the car: operating mode, arming, and manual driving
// by keyboard (WASD or arrows), the on-screen pad or a gamepad.
//
// Safety lives in the controller, not here (core/src/operator.cpp): it
// starts STOPPED and disarmed, refuses MANUAL/AUTO until armed, zeroes the
// request 300 ms after the last manual command (dead-man) and disarms after
// 1.5 s. This strip only streams what the operator is holding, at 20 Hz,
// while the car is in MANUAL; releasing every key or losing focus streams
// zeros, and closing the page stops the stream (the bridge also zeroes it).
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

export function DriveStrip({ tm, readOnly }: { tm: Telemetry; readOnly: boolean }) {
  const d = tm.drive as Drive;
  const [keys, setKeys] = useState<Keys>(NONE);
  const [speed, setSpeed] = useState(0.5);
  const [pad, setPad] = useState<string | null>(null);
  const held = useRef<Keys>(NONE);
  const manual = d.mode === 'manual';

  const setHeld = (k: Keys) => {
    held.current = k;
    setKeys(k);
  };

  // Keyboard, only while in MANUAL and not typing in a field.
  useEffect(() => {
    if (!manual || readOnly) {
      setHeld(NONE);
      return;
    }
    const down = (e: KeyboardEvent) => {
      if (typing(e)) return;
      if (e.code === 'Space') {
        e.preventDefault();
        store.send({ cmd: 'drive_mode', mode: 'stopped' });
        return;
      }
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
  }, [manual, readOnly]);

  // The 20 Hz command stream (MANUAL only).
  useEffect(() => {
    if (!manual || readOnly) return;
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
  }, [manual, readOnly, speed]);

  const press = (k: keyof Keys, on: boolean) => setHeld({ ...held.current, [k]: on });
  const padBtn = (k: keyof Keys, label: string, glyph: string) => (
    <button
      class={`pad-btn pad-${k}`}
      aria-label={label}
      aria-pressed={keys[k]}
      disabled={!manual || readOnly}
      onPointerDown={(e) => {
        (e.currentTarget as HTMLElement).setPointerCapture(e.pointerId);
        press(k, true);
      }}
      onPointerUp={() => press(k, false)}
      onPointerCancel={() => press(k, false)}
      onLostPointerCapture={() => press(k, false)}
    >
      {glyph}
    </button>
  );

  const canArm = !d.armed && !readOnly;
  const state = d.armed
    ? d.mode === 'stopped' ? 'Armed. Choose manual or line following to drive.' : null
    : `Not armed. Last stop: ${LATCH_TEXT[d.latch] ?? d.latch.replace(/_/g, ' ')}.`;
  const restriction = d.restriction.replace(/^Requested \d+%\. Permitted \d+%\. Restriction: /, '').replace(/\.$/, '');

  return (
    <section class="drive-strip" aria-label="Driving">
      <div class="drive-modes">
        <div class="eyebrow">
          Driving
          {tm.car?.line.stand_test && <span class="st-warn"> · stand test: line taken as centred, wheels off the ground only</span>}
        </div>
        <div class="seg-group" role="radiogroup" aria-label="Operating mode">
          {MODES.map((m) => (
            <button
              key={m.id}
              role="radio"
              aria-checked={d.mode === m.id}
              class={`seg-btn${d.mode === m.id ? ' on' : ''}`}
              disabled={readOnly || (m.id !== 'stopped' && !d.armed)}
              onClick={() => store.send({ cmd: 'drive_mode', mode: m.id })}
            >
              {m.label}
            </button>
          ))}
        </div>
        <div class="arm-row">
          {d.armed ? (
            <button class="btn" disabled={readOnly} onClick={() => store.send({ cmd: 'disarm' })}>
              Disarm
            </button>
          ) : (
            <button class="btn arm" disabled={!canArm} onClick={() => store.send({ cmd: 'arm' })}>
              Arm
            </button>
          )}
          {state && (
            <span class={`arm-state${d.armed ? '' : ' st-warn'}`}>
              {!d.armed && <StatusIcon status="warn" />}
              {state}
            </span>
          )}
        </div>
      </div>

      <div class="drive-manual" aria-disabled={!manual}>
        <div class="eyebrow">
          Manual {manual ? <>· hold W A S D or the arrows, Space stops</> : <>· select Manual to use</>}
        </div>
        <div class="manual-body">
          <div class="pad" role="group" aria-label="Direction pad">
            {padBtn('f', 'Forward', '▲')}
            {padBtn('l', 'Left', '◀')}
            {padBtn('r', 'Right', '▶')}
            {padBtn('b', 'Reverse', '▼')}
          </div>
          <div class="manual-side">
            <div class="ctl-row">
              <label for="mspeed">Requested speed</label>
              <input id="mspeed" type="range" min={0.1} max={1} step={0.05} value={speed} disabled={readOnly} onInput={(e) => setSpeed(Number((e.target as HTMLInputElement).value))} />
              <span class="num r">{Math.round(speed * 100)}%</span>
            </div>
            <p class="note">
              {manual
                ? d.deadman_released
                  ? 'No commands arriving: the dead-man is holding the car still.'
                  : d.throttle === 0 && d.turn === 0
                    ? 'No key held: the car is holding still.'
                    : `Driving: throttle ${Math.round(d.throttle * 100)}%, turn ${Math.round(d.turn * 100)}%.`
                : 'The same weather envelope, obstacle stop, E-stop and watchdogs apply to manual driving.'}
              {pad && manual && <> Gamepad: {pad}; hold a shoulder or trigger button to drive.</>}
            </p>
          </div>
        </div>
      </div>

      <div class="drive-limit">
        <div class="eyebrow">Requested and permitted</div>
        <div class="rp">
          <div>
            <span class="rp-k">Requested</span>
            <span class="num">{Math.round(d.requested_pct)}<span class="u"> %</span></span>
          </div>
          <div class="perm">
            <span class="rp-k">Permitted</span>
            <span class="num">{Math.round(d.permitted_pct)}<span class="u"> %</span></span>
          </div>
        </div>
        <div class="rp-bar" role="meter" aria-valuemin={0} aria-valuemax={100} aria-valuenow={d.permitted_pct} aria-label="Permitted against requested speed">
          <i class="req" style={{ width: `${Math.min(100, d.requested_pct)}%` }} />
          <i class="perm" style={{ width: `${Math.min(100, d.permitted_pct)}%` }} />
        </div>
        <p class="note">{d.binding === 'stopped' ? (d.armed ? 'Stopped. Choose a mode to drive.' : 'Stopped and not armed: nothing will move.') : restriction === 'none' ? 'Nothing is restricting the request.' : <>Restricted by {tidy(restriction).replace(/\bmu\b/g, 'μ').replace(/m\/s2\b/g, 'm/s²')}.</>}</p>
      </div>
    </section>
  );
}
