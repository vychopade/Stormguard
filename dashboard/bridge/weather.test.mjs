// SPDX-License-Identifier: Apache-2.0
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { reduceOpenMeteo, WeatherGateway, openMeteoUrl } from './weather.mjs';

const now = 1765000000;
const fixture = {
  current: { time: now, temperature_2m: -1.5, precipitation: 0.1, weather_code: 56 },
  hourly: {
    time: [now - 1800, now + 1800, now + 5400, now + 9000, now + 20000],
    precipitation_probability: [40, 80, 60, 20, 100],
    precipitation: [0.1, 0.4, 0.2, 0, 5],
    temperature_2m: [-1, -2, -3.5, -2, -10],
    weather_code: [3, 56, 61, 3, 75],
  },
};

test('reduces next-hour probability, accumulation, 3 h minimum and freezing flag', () => {
  const r = reduceOpenMeteo(fixture, now);
  assert.equal(r.precip_prob_1h, 0.8);
  assert.ok(Math.abs(r.precip_mm_1h - 0.5) < 1e-9);
  assert.equal(r.temp_min_3h_c, -3.5);  // the +20000 s sample is outside 3 h
  assert.equal(r.freezing_precip, true);
  assert.equal(r.precip_kind, 'freezing');
});

test('rejects responses without hourly data', () => {
  assert.throws(() => reduceOpenMeteo({}, now));
  assert.throws(() => reduceOpenMeteo({ hourly: { time: [now - 99999] } }, now));
});

test('URL requests unix time and the needed variables', () => {
  const u = new URL(openMeteoUrl(53.55, -113.49));
  assert.equal(u.searchParams.get('timeformat'), 'unixtime');
  assert.match(u.searchParams.get('hourly'), /precipitation_probability/);
});

test('gateway keeps the last good forecast and marks it stale on failure', async () => {
  let fail = false;
  const fetchImpl = async () => {
    if (fail) throw new Error('offline');
    return { ok: true, json: async () => ({ ...fixture, hourly: { ...fixture.hourly, time: fixture.hourly.time.map((t) => t - now + Math.floor(Date.now() / 1000)) } }) };
  };
  const g = new WeatherGateway({ lat: 1, lon: 2, cachePath: '/tmp/sg-weather-test/forecast.json', fetchImpl });
  await g.refresh();
  assert.equal(g.status.state, 'ok');
  fail = true;
  await g.refresh();
  assert.equal(g.status.state, 'stale');
  assert.equal(g.status.from_cache, true);
  const cmd = JSON.parse(g.commandLine());
  assert.equal(cmd.cmd, 'forecast');
  assert.equal(cmd.from_cache, true);
  assert.ok(cmd.age_s >= 0);
});

test('gateway without a location is disabled, not failing', async () => {
  const g = new WeatherGateway({ lat: null, lon: null, cachePath: '/tmp/x.json' });
  await g.refresh();
  assert.equal(g.status.state, 'disabled');
  assert.equal(g.commandLine(), null);
});
