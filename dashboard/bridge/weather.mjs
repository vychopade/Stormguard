// SPDX-License-Identifier: Apache-2.0
// Weather gateway: fetches Open-Meteo forecasts (and optionally Environment and
// Climate Change Canada alerts), reduces them to the small Forecast record the
// safety core understands, and caches the last good result on disk so the
// system keeps a (clearly aged) forecast when offline.
//
// This runs on the dashboard host, never on the QNX control path: network
// latency and failures here can only make the forecast older, which the core
// already handles (forecast_max_age).

import { readFile, writeFile, mkdir } from 'node:fs/promises';
import { dirname } from 'node:path';

// WMO weather interpretation codes used by Open-Meteo.
export const FREEZING_CODES = new Set([56, 57, 66, 67]);       // freezing drizzle / rain
export const SNOW_CODES = new Set([71, 73, 75, 77, 85, 86]);   // snow fall / grains / showers

/** Builds the Open-Meteo request URL. */
export function openMeteoUrl(lat, lon) {
  const p = new URLSearchParams({
    latitude: String(lat),
    longitude: String(lon),
    hourly: 'precipitation_probability,precipitation,temperature_2m,weather_code',
    current: 'temperature_2m,precipitation,weather_code',
    forecast_hours: '4',
    timeformat: 'unixtime',
    timezone: 'GMT',
  });
  return `https://api.open-meteo.com/v1/forecast?${p}`;
}

/**
 * Reduces an Open-Meteo response to the core's forecast fields.
 * Pure function (unit-tested with a fixture).
 */
export function reduceOpenMeteo(json, nowUnix = Math.floor(Date.now() / 1000)) {
  const h = json?.hourly;
  if (!h || !Array.isArray(h.time)) throw new Error('open-meteo: missing hourly block');
  const idx = [];
  for (let i = 0; i < h.time.length; i++) {
    const t = Number(h.time[i]);
    // hours that overlap [now - 1h, now + 3h]
    if (t + 3600 > nowUnix && t <= nowUnix + 3 * 3600) idx.push(i);
  }
  if (idx.length === 0) throw new Error('open-meteo: no hourly data covering now');
  const next1 = idx.filter((i) => Number(h.time[i]) <= nowUnix + 3600);
  const pick = (arr, ids) => ids.map((i) => Number(arr?.[i])).filter((v) => Number.isFinite(v));
  const prob1 = pick(h.precipitation_probability, next1);
  const mm1 = pick(h.precipitation, next1);
  const temp3 = pick(h.temperature_2m, idx);
  const codes = pick(h.weather_code, idx);
  const freezing = codes.some((c) => FREEZING_CODES.has(c));
  const snow = codes.some((c) => SNOW_CODES.has(c));
  return {
    precip_prob_1h: prob1.length ? Math.max(...prob1) / 100 : 0,
    precip_mm_1h: mm1.length ? mm1.reduce((a, b) => a + b, 0) : 0,
    temp_min_3h_c: temp3.length ? Math.min(...temp3) : null,
    // Snow on a sub-zero road is treated like freezing precipitation for the
    // purpose of "moisture is coming"; the UI shows which one it was.
    freezing_precip: freezing || snow,
    precip_kind: freezing ? 'freezing' : snow ? 'snow' : prob1.some((p) => p >= 50) ? 'rain' : 'none',
    current_temp_c: Number.isFinite(Number(json?.current?.temperature_2m)) ? Number(json.current.temperature_2m) : null,
    issued_unix: Number(json?.current?.time) || nowUnix,
  };
}

export class WeatherGateway {
  constructor({ lat, lon, cachePath, intervalS = 600, fetchImpl = globalThis.fetch, log = console }) {
    this.lat = lat;
    this.lon = lon;
    this.cachePath = cachePath;
    this.intervalS = intervalS;
    this.fetch = fetchImpl;
    this.log = log;
    this.status = { provider: 'open-meteo', state: 'idle', last_ok_unix: null, last_error: null, from_cache: false };
    this.forecast = null; // { ...reduced, fetched_unix }
  }

  async loadCache() {
    try {
      const c = JSON.parse(await readFile(this.cachePath, 'utf8'));
      if (c && c.fetched_unix) {
        this.forecast = c;
        this.status = { ...this.status, state: 'cached', from_cache: true, last_ok_unix: c.fetched_unix };
      }
    } catch { /* no cache yet */ }
  }

  async refresh() {
    if (this.lat == null || this.lon == null) {
      this.status = { ...this.status, state: 'disabled', last_error: 'no location configured' };
      return;
    }
    const ctl = new AbortController();
    const timer = setTimeout(() => ctl.abort(), 10000);
    try {
      const res = await this.fetch(openMeteoUrl(this.lat, this.lon), { signal: ctl.signal });
      if (!res.ok) throw new Error(`HTTP ${res.status}`);
      const reduced = reduceOpenMeteo(await res.json());
      this.forecast = { ...reduced, fetched_unix: Math.floor(Date.now() / 1000) };
      this.status = { ...this.status, state: 'ok', last_ok_unix: this.forecast.fetched_unix, last_error: null, from_cache: false };
      try {
        await mkdir(dirname(this.cachePath), { recursive: true });
        await writeFile(this.cachePath, JSON.stringify(this.forecast));
      } catch (e) { this.log.warn?.(`weather cache write failed: ${e.message}`); }
    } catch (e) {
      this.status = { ...this.status, state: this.forecast ? 'stale' : 'failed', last_error: String(e.message || e), from_cache: !!this.forecast };
    } finally {
      clearTimeout(timer);
    }
  }

  /** Command line for the runtime, or null if there is nothing to send. */
  commandLine(nowUnix = Math.floor(Date.now() / 1000)) {
    const f = this.forecast;
    if (!f) return null;
    return JSON.stringify({
      cmd: 'forecast',
      precip_prob_1h: f.precip_prob_1h,
      precip_mm_1h: f.precip_mm_1h,
      temp_min_3h_c: f.temp_min_3h_c ?? 0,
      freezing_precip: f.freezing_precip,
      alert_level: 0,
      issued_unix: f.issued_unix,
      age_s: Math.max(0, nowUnix - f.fetched_unix),
      from_cache: this.status.from_cache,
    });
  }
}
