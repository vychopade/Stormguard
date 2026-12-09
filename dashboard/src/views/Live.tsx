import type { State } from '../store';
import { HISTORY_S } from '../store';
import { Chart } from '../components/Chart';
import { CarPanel, EnvelopePanel, EventTable, EvidencePanel, ForecastPanel, HazardPanel, LinkPanel, ModePanel, SensorsPanel, SimPanel, SurfaceReadingsPanel, TimingPanel, VehiclePanel } from '../components/panels';
import { MODE_STATUS, fmt } from '../util';
import { DriveStrip } from '../components/DriveStrip';
import type { Mode } from '../types';

const modeColor = (m: string) => `--${MODE_STATUS[m as Mode] ?? 'muted'}`.replace('--muted', '--rule-strong');

type LegendItem = { label: string; color: string; dash?: boolean; value: string };

function ChartPanel({ title, unit, note, legend, size, children }: { title: string; unit: string; note?: string; legend: LegendItem[]; size?: 'lg' | 'sm'; children: preact.ComponentChildren }) {
  return (
    <div class={`chart-panel ${size ?? ''}`}>
      <div class="chart-head">
        <h3>
          {title}
          {unit && <span class="unit"> {unit}</span>}
        </h3>
        {note && <span class="chart-note">{note}</span>}
        <div class="legend">
          {legend.map((l) => (
            <span key={l.label}>
              <span class={`sw${l.dash ? ' dash' : ''}`} style={{ background: `var(${l.color})`, color: `var(${l.color})` }} />
              {l.label}
              <span class="val num">{l.value}</span>
            </span>
          ))}
        </div>
      </div>
      {children}
    </div>
  );
}

export function Live({ s, themeKey, frozen }: { s: State; themeKey: string; frozen?: boolean }) {
  const tm = s.latest!;
  const S = s.series;
  const last = (a: (number | null)[]) => (a.length ? a[a.length - 1] : null);
  const common = { t: S.t, window: HISTORY_S, themeKey };
  const readOnly = tm.source === 'replay';
  const car = tm.car != null;
  return (
    <div class={`hmi${frozen ? ' frozen' : ''}`}>
      <div class="col left">
        <ModePanel tm={tm} />
        <HazardPanel tm={tm} />
        <EnvelopePanel tm={tm} />
        <EvidencePanel tm={tm} />
        <SurfaceReadingsPanel tm={tm} />
      </div>
      <div class="col center">
        {tm.drive && <DriveStrip tm={tm} readOnly={readOnly} />}
          <div class={`charts${car ? ' with-car' : ''}`}>
            <ChartPanel
              size="lg"
              title="Surface temperature"
              unit="°C"
              note="dashed line is freezing"
              legend={[
                { label: 'Fused', color: '--s1', value: fmt(last(S.surface), 1) },
                { label: 'IR', color: '--s2', value: fmt(last(S.ir), 1) },
                { label: 'Contact', color: '--s3', value: fmt(last(S.contact), 1) },
                { label: 'Dew point', color: '--s-neutral', dash: true, value: fmt(last(S.dew), 1) },
              ]}
            >
              <Chart
                {...common}
                unit="°C"
                series={[S.surface, S.ir, S.contact, S.dew]}
                specs={[
                  { label: 'fused', color: '--s1', width: 2 },
                  { label: 'ir', color: '--s2', width: 1.25 },
                  { label: 'contact', color: '--s3', width: 1.25 },
                  { label: 'dew', color: '--s-neutral', dash: true, width: 1.25 },
                ]}
                minSpan={4}
                refs={[{ value: 0, label: '0 °C', color: '--crit' }]}
              />
            </ChartPanel>
            {car ? (
              <ChartPanel
                title="Wheel speed"
                unit="rpm"
                note="shaded area is what the envelope allows"
                legend={[
                  { label: 'Left', color: '--s1', value: fmt(last(S.left), 0) },
                  { label: 'Right', color: '--s3', value: fmt(last(S.right), 0) },
                  { label: 'Setpoint', color: '--s2', value: fmt(last(S.setpoint), 0) },
                  { label: 'Allowed', color: '--s-neutral', value: fmt(last(S.envCap), 0) },
                ]}
              >
                <Chart
                  {...common}
                  unit="rpm"
                  series={[S.left, S.right, S.setpoint, S.envCap]}
                  specs={[
                    { label: 'left', color: '--s1', digits: 0, width: 1.25 },
                    { label: 'right', color: '--s3', digits: 0, width: 1.25 },
                    { label: 'setpoint', color: '--s2', digits: 0, width: 2 },
                    { label: 'allowed', color: '--s-neutral', digits: 0, width: 1, fill: true },
                  ]}
                  yRange={[0, 130]}
                />
              </ChartPanel>
            ) : (
              <ChartPanel
                title="Wheel speed"
                unit="rpm"
                note="shaded area is the mode cap"
                legend={[
                  { label: 'Measured', color: '--s1', value: fmt(last(S.measured), 0) },
                  { label: 'Setpoint', color: '--s2', value: fmt(last(S.setpoint), 0) },
                  { label: 'Mode cap', color: '--s-neutral', value: fmt(last(S.cap), 0) },
                ]}
              >
                <Chart
                  {...common}
                  unit="rpm"
                  series={[S.measured, S.setpoint, S.cap]}
                  specs={[
                    { label: 'measured', color: '--s1', digits: 0, width: 1.25 },
                    { label: 'setpoint', color: '--s2', digits: 0, width: 2 },
                    { label: 'cap', color: '--s-neutral', digits: 0, width: 1, fill: true },
                  ]}
                  yRange={[0, 160]}
                />
              </ChartPanel>
            )}
            <div class="small-multiples">
              <ChartPanel
                size="sm"
                title="Wetness"
                unit=""
                legend={[
                  { label: 'Filtered', color: '--s1', value: fmt(last(S.wetness), 2) },
                  { label: 'Raw', color: '--s-neutral', dash: true, value: fmt(last(S.wetRaw), 2) },
                ]}
              >
                <Chart
                  {...common}
                  unit="index"
                  series={[S.wetRaw, S.wetness]}
                  specs={[
                    { label: 'raw', color: '--s-neutral', dash: true, digits: 2, width: 1 },
                    { label: 'filtered', color: '--s1', digits: 2, width: 2 },
                  ]}
                  yRange={[0, 1]}
                  refs={[
                    { value: 0.35, label: 'wet 0.35' },
                    { value: 0.2, label: 'dry 0.20' },
                  ]}
                />
              </ChartPanel>
              <ChartPanel size="sm" title="Risk" unit="" note="band below shows mode" legend={[{ label: 'Risk', color: '--s1', value: fmt(last(S.risk), 0) }]}>
                <Chart {...common} unit="" series={[S.risk]} specs={[{ label: 'risk', color: '--s1', digits: 0, width: 2 }]} yRange={[0, 100]} modeBand={{ t: S.t, mode: S.mode, colorOf: modeColor }} />
              </ChartPanel>
              {car && (
                <ChartPanel
                  size="sm"
                  title="Range ahead"
                  unit="m"
                  legend={[
                    { label: 'ToF', color: '--s1', value: fmt(last(S.range), 2) },
                    { label: 'Stopping', color: '--s2', dash: true, value: fmt(last(S.stopDist), 2) },
                  ]}
                >
                  <Chart
                    {...common}
                    unit="m"
                    series={[S.range, S.stopDist]}
                    specs={[
                      { label: 'range', color: '--s1', digits: 2, width: 2 },
                      { label: 'stop distance', color: '--s2', dash: true, digits: 2, width: 1.25 },
                    ]}
                    yRange={[0, 1.5]}
                  />
                </ChartPanel>
              )}
            </div>
          </div>
      </div>
      <div class="col right">
        {car && <CarPanel tm={tm} />}
        <VehiclePanel tm={tm} readOnly={readOnly} />
        <TimingPanel tm={tm} />
        <SensorsPanel tm={tm} />
        <ForecastPanel tm={tm} gw={s.gateway} />
        <LinkPanel tm={tm} />
        {tm.source === 'simulation' && <SimPanel tm={tm} />}
      </div>
      <div class="journal-row">
        <h2 class="section-title">
          <span>Event journal</span>
          <span class="aside">{s.events.length} events · newest first</span>
        </h2>
        <div class="journal-body">
          <EventTable events={s.events} limit={60} />
        </div>
      </div>
    </div>
  );
}
