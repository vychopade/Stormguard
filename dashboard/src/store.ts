// WebSocket client + in-memory telemetry history. Holds only what the runtime
// sent; nothing here synthesises values.
import type { EventT, Gateway, Processes, Telemetry } from './types';

export const HISTORY_S = 180;

export interface Series {
  t: number[];
  surface: (number | null)[];
  ir: (number | null)[];
  contact: (number | null)[];
  dew: (number | null)[];
  wetness: (number | null)[];
  wetRaw: (number | null)[];
  measured: (number | null)[];
  setpoint: (number | null)[];
  cap: (number | null)[];
  envCap: (number | null)[];
  left: (number | null)[];
  right: (number | null)[];
  range: (number | null)[];
  stopDist: (number | null)[];
  risk: (number | null)[];
  mode: string[];
}

export interface State {
  connected: boolean;
  gateway: Gateway | null;
  processes: Processes | null;
  latest: Telemetry | null;
  events: EventT[];
  series: Series;
  lastMessageAt: number;
  version: number;
}

const emptySeries = (): Series => ({ t: [], surface: [], ir: [], contact: [], dew: [], wetness: [], wetRaw: [], measured: [], setpoint: [], cap: [], envCap: [], left: [], right: [], range: [], stopDist: [], risk: [], mode: [] });

const ch = (tm: Telemetry, id: string) => {
  const c = tm.channels.find((x) => x.id === id);
  return c && c.value != null && (c.health === 'ok' || c.health === 'suspect') ? c.value : null;
};

export class Store {
  state: State = { connected: false, gateway: null, processes: null, latest: null, events: [], series: emptySeries(), lastMessageAt: 0, version: 0 };
  private listeners = new Set<() => void>();
  private ws: WebSocket | null = null;
  private pending = false;

  subscribe(fn: () => void) {
    this.listeners.add(fn);
    return () => this.listeners.delete(fn);
  }

  private emit() {
    // Coalesce bursts (history replay, 10 Hz telemetry) into one render per frame.
    if (this.pending) return;
    this.pending = true;
    requestAnimationFrame(() => {
      this.pending = false;
      this.state = { ...this.state, version: this.state.version + 1 };
      this.listeners.forEach((l) => l());
    });
  }

  connect() {
    const url = `${location.protocol === 'https:' ? 'wss' : 'ws'}://${location.host}/ws`;
    const ws = new WebSocket(url);
    this.ws = ws;
    ws.onopen = () => {
      this.state.connected = true;
      this.emit();
    };
    ws.onclose = () => {
      this.state.connected = false;
      this.ws = null;
      this.emit();
      setTimeout(() => this.connect(), 1000);
    };
    ws.onmessage = (m) => this.ingest(JSON.parse(String(m.data)));
  }

  /** Sends a command; false when the bridge is not connected (nothing was sent). */
  send(cmd: Record<string, string | number | boolean>): boolean {
    if (this.ws?.readyState !== WebSocket.OPEN) return false;
    this.ws.send(JSON.stringify(cmd));
    return true;
  }

  ingest(msg: any) {
    // Only telemetry counts for staleness: the bridge's own gateway and
    // process messages keep arriving while the controller is silent.
    if (msg.type === 'telemetry') {
      this.state.lastMessageAt = performance.now();
      this.addTelemetry(msg as Telemetry);
    }
    else if (msg.type === 'event') this.addEvent(msg as EventT);
    else if (msg.type === 'gateway') {
      this.state.gateway = msg as Gateway;
      if (!this.state.gateway.runtime_connected) this.state.processes = null;
    } else if (msg.type === 'processes') this.state.processes = msg as Processes;
    else if (msg.type === 'history') {
      this.state.series = emptySeries();
      this.state.events = [];
      for (const t of msg.telemetry as Telemetry[]) this.addTelemetry(t);
      if ((msg.telemetry as Telemetry[]).length) this.state.lastMessageAt = performance.now();
      for (const e of msg.events as EventT[]) this.addEvent(e);
    }
    this.emit();
  }

  private addEvent(e: EventT) {
    const ev = this.state.events;
    if (ev.length && e.seq <= ev[ev.length - 1].seq && e.source === ev[ev.length - 1].source) {
      // Runtime restarted (sequence went backwards): start a fresh log.
      if (e.seq < ev[ev.length - 1].seq) this.state.events = [];
      else return;
    }
    this.state.events.push(e);
    if (this.state.events.length > 1000) this.state.events.shift();
  }

  private addTelemetry(tm: Telemetry) {
    const s = this.state.series;
    if (s.t.length && tm.t < s.t[s.t.length - 1]) this.state.series = emptySeries(); // runtime restarted
    const S = this.state.series;
    S.t.push(tm.t);
    S.surface.push(tm.hazard.surface_c);
    S.ir.push(ch(tm, 'surface_ir'));
    S.contact.push(ch(tm, 'surface_contact'));
    S.dew.push(tm.hazard.dew_point_c);
    S.wetness.push(tm.hazard.wetness);
    S.wetRaw.push(ch(tm, 'wetness'));
    S.measured.push(tm.channels.find((c) => c.id === 'wheel_speed')?.health === 'ok' ? tm.vehicle.measured_rpm : null);
    S.setpoint.push(tm.vehicle.setpoint_rpm);
    S.cap.push(tm.vehicle.cap_rpm);
    S.envCap.push(tm.envelope?.enabled ? tm.envelope.cap_rpm : null);
    S.left.push(tm.car && ch(tm, 'wheel_speed') != null ? tm.car.left_rpm : null);
    S.right.push(tm.car && ch(tm, 'wheel_speed_r') != null ? tm.car.right_rpm : null);
    S.range.push(tm.car ? tm.car.range_m : null);
    S.stopDist.push(tm.car ? tm.car.stop_distance_m : null);
    S.risk.push(tm.hazard.risk);
    S.mode.push(tm.mode.active);
    const cutoff = tm.t - HISTORY_S;
    let drop = 0;
    while (drop < S.t.length && S.t[drop] < cutoff) drop++;
    if (drop > 0) for (const k of Object.keys(S) as (keyof Series)[]) (S[k] as unknown[]).splice(0, drop);
    this.state.latest = tm;
  }
}

export const store = new Store();
