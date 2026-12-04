import type { State } from '../store';
import { HISTORY_S } from '../store';
import { Chart } from '../components/Chart';
import { CarPanel, EnvelopePanel, EventTable, ForecastPanel, LinkPanel, SensorsPanel, SimPanel, StatePanel, VehiclePanel } from '../components/panels';
import { MODE_STATUS, fmt } from '../util';
import type { Mode } from '../types';

const modeColor = (m: string) => `--${MODE_STATUS[m as Mode] ?? 'muted'}`.replace('--muted', '--rule-strong');

function ChartPanel({ title, unit, legend, children }: { title: string; unit: string; legend: { label: string; color: string; dash?: boolean; value: string }[]; children: preact.ComponentChildren }) {
  return (
    <div class="chart-panel">
      <div class="chart-head">
        <h3>
          {title} <span class="unit">{unit}</span>
        </h3>
        <div class="legend">
          {legend.map((l) => (
            <span key={l.label}>
              <span class={`sw${l.dash ? ' dash' : ''}`} style={{ background: `var(${l.color})`, color: `var(${l.color})` }} />
              {l.label}
              <span class="val">{l.value}</span>
            </span>
          ))}
        </div>
      </div>
      {children}
    </div>
  );
}

export function Live({ s, themeKey }: { s: State; themeKey: string }) {
  const tm = s.latest!;
  const S = s.series;
  const last = <T,>(a: T[]) => (a.length ? a[a.length - 1] : null);
  const common = { t: S.t, window: HISTORY_S, themeKey };
  const readOnly = tm.source === 'replay';
  return (
    <div class="live">
      <div class="col left">
        <StatePanel tm={tm} />
        <EnvelopePanel tm={tm} />
      </div>
      <div class="col center">
        <ChartPanel
          title="Surface temperature"
          unit="°C"
          legend={[
            { label: 'Fused', color: '--s1', value: fmt(last(S.surface) as number | null, 1) },
            { label: 'IR', color: '--s2', value: fmt(last(S.ir) as number | null, 1) },
            { label: 'Contact', color: '--s3', value: fmt(last(S.contact) as number | null, 1) },
            { label: 'Dew point', color: '--s-neutral', value: fmt(last(S.dew) as number | null, 1) },
          ]}
        >
          <Chart
            {...common}
            unit="°C"
            series={[S.surface, S.ir, S.contact, S.dew]}
            specs={[
              { label: 'fused', color: '--s1' },
              { label: 'ir', color: '--s2' },
              { label: 'contact', color: '--s3' },
              { label: 'dew', color: '--s-neutral' },
            ]}
            minSpan={4}
            refs={[{ value: 0, label: '0 °C', color: '--crit' }]}
          />
        </ChartPanel>
        <ChartPanel
          title="Surface wetness"
          unit="index 0–1"
          legend={[
            { label: 'Filtered', color: '--s1', value: fmt(last(S.wetness) as number | null, 2) },
            { label: 'Raw', color: '--s-neutral', dash: true, value: fmt(last(S.wetRaw) as number | null, 2) },
          ]}
        >
          <Chart
            {...common}
            unit="index"
            series={[S.wetness, S.wetRaw]}
            specs={[
              { label: 'filtered', color: '--s1', digits: 2 },
              { label: 'raw', color: '--s-neutral', dash: true, digits: 2 },
            ]}
            yRange={[0, 1]}
            refs={[
              { value: 0.35, label: 'wet on 0.35' },
              { value: 0.2, label: 'off 0.20' },
            ]}
          />
        </ChartPanel>
        {tm.car ? (
          <>
            <ChartPanel
              title="Wheel speed"
              unit="rpm"
              legend={[
                { label: 'Left', color: '--s1', value: fmt(last(S.left) as number | null, 0) },
                { label: 'Right', color: '--s3', value: fmt(last(S.right) as number | null, 0) },
                { label: 'Setpoint', color: '--s2', value: fmt(last(S.setpoint) as number | null, 0) },
                { label: 'Envelope cap', color: '--s-neutral', dash: true, value: fmt(last(S.envCap) as number | null, 0) },
              ]}
            >
              <Chart
                {...common}
                unit="rpm"
                series={[S.left, S.right, S.setpoint, S.envCap]}
                specs={[
                  { label: 'left', color: '--s1', digits: 0 },
                  { label: 'right', color: '--s3', digits: 0 },
                  { label: 'setpoint', color: '--s2', digits: 0 },
                  { label: 'envelope cap', color: '--s-neutral', dash: true, digits: 0 },
                ]}
                yRange={[0, 130]}
              />
            </ChartPanel>
            <ChartPanel
              title="Range ahead"
              unit="m"
              legend={[
                { label: 'ToF range', color: '--s1', value: fmt(last(S.range) as number | null, 2) },
                { label: 'Stopping distance', color: '--s2', dash: true, value: fmt(last(S.stopDist) as number | null, 2) },
              ]}
            >
              <Chart
                {...common}
                unit="m"
                series={[S.range, S.stopDist]}
                specs={[
                  { label: 'range', color: '--s1', digits: 2 },
                  { label: 'stop distance', color: '--s2', dash: true, digits: 2 },
                ]}
                yRange={[0, 1.5]}
              />
            </ChartPanel>
          </>
        ) : (
          <ChartPanel
            title="Wheel speed"
            unit="rpm"
            legend={[
              { label: 'Measured', color: '--s1', value: fmt(last(S.measured) as number | null, 0) },
              { label: 'Setpoint', color: '--s2', value: fmt(last(S.setpoint) as number | null, 0) },
              { label: 'Mode cap', color: '--s-neutral', dash: true, value: fmt(last(S.cap) as number | null, 0) },
            ]}
          >
            <Chart
              {...common}
              unit="rpm"
              series={[S.measured, S.setpoint, S.cap]}
              specs={[
                { label: 'measured', color: '--s1', digits: 0 },
                { label: 'setpoint', color: '--s2', digits: 0 },
                { label: 'cap', color: '--s-neutral', dash: true, digits: 0 },
              ]}
              yRange={[0, 160]}
            />
          </ChartPanel>
        )}
        <ChartPanel title="Risk index and mode" unit="0–100" legend={[{ label: 'Risk', color: '--s1', value: fmt(last(S.risk) as number | null, 0) }]}>
          <Chart {...common} unit="" series={[S.risk]} specs={[{ label: 'risk', color: '--s1', digits: 0 }]} yRange={[0, 100]} modeBand={{ t: S.t, mode: S.mode, colorOf: modeColor }} />
        </ChartPanel>
      </div>
      <div class="col right">
        {tm.car && <CarPanel tm={tm} />}
        <VehiclePanel tm={tm} readOnly={readOnly} />
        <SensorsPanel tm={tm} />
        <LinkPanel tm={tm} />
        <ForecastPanel tm={tm} gw={s.gateway} />
        {tm.source === 'simulation' && <SimPanel tm={tm} />}
      </div>
      <div class="events-row">
        <div class="section">
          <h2 class="section-title">
            <span>Event log</span>
            <span class="aside">{s.events.length} events · newest first</span>
          </h2>
          <EventTable events={s.events} limit={40} />
        </div>
      </div>
    </div>
  );
}
