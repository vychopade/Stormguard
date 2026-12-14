// Formatting and status mapping. Status colours are only ever applied
// together with an icon and a text label (see docs/DESIGN_SYSTEM.md).
import type { Hazard, Health, Mode } from './types';

export type Status = 'ok' | 'warn' | 'serious' | 'crit' | 'muted';

export const MODE_LABEL: Record<Mode, string> = {
  normal: 'Normal',
  caution: 'Caution',
  restricted: 'Restricted',
  degraded: 'Degraded',
  severe: 'Severe',
  safe_stop: 'Safe stop',
  estop: 'Emergency stop',
};
export const MODE_STATUS: Record<Mode, Status> = {
  normal: 'ok',
  caution: 'warn',
  restricted: 'serious',
  degraded: 'serious',
  severe: 'crit',
  safe_stop: 'crit',
  estop: 'crit',
};
export const HAZARD_LABEL: Record<Hazard, string> = {
  clear: 'Clear',
  wet: 'Wet surface',
  frost_risk: 'Frost risk',
  icing_possible: 'Icing possible',
  icing_likely: 'Icing likely',
};
export const HAZARD_STATUS: Record<Hazard, Status> = {
  clear: 'ok',
  wet: 'warn',
  frost_risk: 'warn',
  icing_possible: 'serious',
  icing_likely: 'crit',
};
export const HEALTH_STATUS: Record<Health, Status> = {
  ok: 'ok',
  suspect: 'warn',
  stale: 'serious',
  invalid: 'crit',
  missing: 'muted',
};

export const CHANNEL_LABEL: Record<string, string> = {
  air_temp: 'Air temperature',
  humidity: 'Relative humidity',
  pressure: 'Pressure',
  surface_ir: 'Surface (IR)',
  surface_contact: 'Surface (contact)',
  wetness: 'Wetness',
  wheel_speed: 'Wheel speed',
  wheel_speed_r: 'Wheel speed (right)',
  range: 'Range ahead (ToF)',
};
/** Optional sensors the build may leave out. A channel listed here that has
 *  never reported (health 'missing') is shown as "not fitted" and left out of
 *  the healthy count, so a deliberately absent part does not read as a fault.
 *  The car's roadside unit has no IR thermometer (docs/DECISIONS.md). */
const OPTIONAL_CHANNELS = new Set(['surface_ir']);
export const notFitted = (c: { id: string; health: string }) => OPTIONAL_CHANNELS.has(c.id) && c.health === 'missing';
export const UNIT_LABEL: Record<string, string> = { degC: '°C', '%RH': '%RH', hPa: 'hPa', index: '', rpm: 'rpm', m: 'm' };

export const DASH = '—';

export function fmt(v: number | null | undefined, digits = 1, unit = ''): string {
  if (v == null || !Number.isFinite(v)) return DASH;
  const s = v.toFixed(digits).replace(/^-(0\.?0*)$/, '$1');
  return unit ? `${s} ${unit}` : s;
}

export function fmtSigned(v: number | null | undefined, digits = 1): string {
  if (v == null || !Number.isFinite(v)) return DASH;
  return (v > 0 ? '+' : '') + v.toFixed(digits);
}

export function fmtClock(t: number): string {
  const s = Math.max(0, Math.floor(t));
  const h = Math.floor(s / 3600);
  const m = Math.floor((s % 3600) / 60);
  const ss = s % 60;
  const mm = String(m).padStart(2, '0');
  const sss = String(ss).padStart(2, '0');
  return h ? `${h}:${mm}:${sss}` : `${mm}:${sss}`;
}

/** One duration format for the whole console: "45 s", "4 min 37 s", "2.5 h". */
export function fmtDuration(s: number | null | undefined): string {
  if (s == null || !Number.isFinite(s)) return DASH;
  const r = Math.round(s);
  if (r < 90) return `${r} s`;
  if (r < 3600) return r % 60 ? `${Math.floor(r / 60)} min ${r % 60} s` : `${r / 60} min`;
  return `${(s / 3600).toFixed(1)} h`;
}

/** Words for the risk index bands, so the meter is never colour alone. */
export const riskWord = (r: number | null | undefined) => (r == null ? '' : r >= 70 ? 'high' : r >= 45 ? 'elevated' : r >= 20 ? 'moderate' : 'low');

export function fmtUs(v: number | null | undefined): string {
  if (v == null || !Number.isFinite(v)) return DASH;
  if (v >= 10000) return `${(v / 1000).toFixed(1)} ms`;
  return `${Math.round(v)} µs`;
}

export function fmtAgo(unix: number | null | undefined): string {
  if (!unix) return DASH;
  return fmtDuration(Date.now() / 1000 - unix) + ' ago';
}

export function cssVar(name: string): string {
  return getComputedStyle(document.documentElement).getPropertyValue(name).trim();
}
