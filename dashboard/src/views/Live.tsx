import { useEffect, useRef, useState } from 'preact/hooks';
import type { State } from '../store';
import { HISTORY_S } from '../store';
import { Chart } from '../components/Chart';
import { CarPanel, EnvelopePanel, EventTable, FactorsPanel, HazardPanel, ModePanel, SimPanel, VehiclePanel } from '../components/panels';
import { MODE_LABEL, MODE_STATUS, fmt, notFitted } from '../util';
import { DriveStrip } from '../components/DriveStrip';
import type { Mode } from '../types';

const modeColor = (m: string) => `--${MODE_STATUS[m as Mode] ?? 'muted'}`.replace('--muted', '--rule-strong');
const modeLabel = (m: string) => MODE_LABEL[m as Mode] ?? m;

type LegendItem = { label: string; color: string; dash?: boolean; area?: boolean; value: string };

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
              <span class={`sw${l.dash ? ' dash' : ''}${l.area ? ' area' : ''}`} style={{ background: `var(${l.color})`, color: `var(${l.color})` }} />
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

/** A side column that scrolls on its own and says so when content is below the fold. */
function ScrollCol({ cls, children }: { cls: string; children: preact.ComponentChildren }) {
  const ref = useRef<HTMLDivElement>(null);
  const [more, setMore] = useState(false);
  useEffect(() => {
    const el = ref.current!;
    const check = () => setMore(el.scrollHeight - el.scrollTop - el.clientHeight > 8);
    check();
    el.addEventListener('scroll', check, { passive: true });
    const ro = new ResizeObserver(check);
    ro.observe(el);
    for (const c of Array.from(el.children)) ro.observe(c);
    return () => {
      el.removeEventListener('scroll', check);
      ro.disconnect();
    };
  });
  return (
    <div class={`col ${cls}`} ref={ref}>
      {children}
      {more && (
        <button class="more-below" onClick={() => ref.current?.scrollBy({ top: ref.current.clientHeight * 0.8, behavior: 'smooth' })}>
          More below
          <svg width="10" height="10" viewBox="0 0 10 10" aria-hidden="true">
            <path d="M1.5 3.5L5 7l3.5-3.5" fill="none" stroke="currentColor" stroke-width="1.5" />
          </svg>
        </button>
      )}
    </div>
  );
}

export function Live({ s, themeKey, frozen, canSend }: { s: State; themeKey: string; frozen?: boolean; canSend: boolean }) {
  const tm = s.latest!;
  const S = s.series;
  const last = (a: (number | null)[]) => (a.length ? a[a.length - 1] : null);
  const common = { t: S.t, window: HISTORY_S, themeKey };
  const readOnly = tm.source === 'replay';
  const car = tm.car != null;
  // A sensor the build leaves out is not a series with no data: drop it.
  const irFitted = !tm.channels.some((c) => c.id === 'surface_ir' && notFitted(c));
  // The two wheels track each other closely; their mean is the readable line.
  const wheels = S.left.map((l, i) => (l == null || S.right[i] == null ? null : (l + (S.right[i] as number)) / 2));
  const tempLegend: LegendItem[] = [
    { label: 'Fused', color: '--s1', value: fmt(last(S.surface), 1) },
    ...(irFitted ? [{ label: 'IR', color: '--s2', value: fmt(last(S.ir), 1) }] : []),
    { label: 'Contact', color: '--s3', value: fmt(last(S.contact), 1) },
    { label: 'Dew point', color: '--s-neutral', dash: true, value: fmt(last(S.dew), 1) },
  ];
  const tempSeries = irFitted ? [S.surface, S.ir, S.contact, S.dew] : [S.surface, S.contact, S.dew];
  const tempSpecs = [
    { label: 'fused', color: '--s1', width: 2.5 },
    ...(irFitted ? [{ label: 'ir', color: '--s2', width: 1.25 }] : []),
    { label: 'contact', color: '--s3', width: 1.25 },
    { label: 'dew point', color: '--s-neutral', dash: true },
  ];
  return (
    <div class={`hmi${frozen ? ' frozen' : ''}${car ? ' with-car' : ''}`}>
      <ScrollCol cls="left">
        <ModePanel tm={tm} />
        <HazardPanel tm={tm} />
        <EnvelopePanel tm={tm} />
      </ScrollCol>
      <div class="col center">
        {tm.drive && <DriveStrip tm={tm} readOnly={readOnly} canSend={canSend} />}
        <div class="charts">
          <ChartPanel size="lg" title="Surface temperature" unit="°C" legend={tempLegend}>
            <Chart
              {...common}
              unit="°C"
              label={`Surface temperature, last 3 minutes. Fused ${fmt(last(S.surface), 1, '°C')}, dew point ${fmt(last(S.dew), 1, '°C')}.`}
              series={tempSeries}
              specs={tempSpecs}
              minSpan={4}
              refs={[{ value: 0, label: '0 °C freezing' }]}
            />
          </ChartPanel>
          {car ? (
            <ChartPanel
              title="Wheel speed"
              unit="rpm"
              note="shaded: what the weather limit allows"
              legend={[
                { label: 'Measured', color: '--s1', value: S.left.length ? `${fmt(last(S.left), 0)} / ${fmt(last(S.right), 0)}` : '—' },
                { label: 'Setpoint', color: '--s2', value: fmt(last(S.setpoint), 0) },
                { label: 'Weather limit', color: '--s-neutral', area: true, value: fmt(last(S.envCap), 0) },
              ]}
            >
              <Chart
                {...common}
                unit="rpm"
                label={`Wheel speed, last 3 minutes. Left ${fmt(last(S.left), 0, 'rpm')}, right ${fmt(last(S.right), 0, 'rpm')}, setpoint ${fmt(last(S.setpoint), 0, 'rpm')}, weather limit ${fmt(last(S.envCap), 0, 'rpm')}.`}
                series={[S.envCap, wheels, S.setpoint]}
                specs={[
                  { label: 'weather limit', color: '--s-neutral', digits: 0, width: 1, fill: true },
                  { label: 'measured (mean)', color: '--s1', digits: 0, width: 2 },
                  { label: 'setpoint', color: '--s2', digits: 0, width: 2, dash: true },
                ]}
                yRange={[0, 130]}
              />
            </ChartPanel>
          ) : (
            <ChartPanel
              title="Wheel speed"
              unit="rpm"
              note="shaded: the mode limit"
              legend={[
                { label: 'Measured', color: '--s1', value: fmt(last(S.measured), 0) },
                { label: 'Setpoint', color: '--s2', value: fmt(last(S.setpoint), 0) },
                { label: 'Mode limit', color: '--s-neutral', area: true, value: fmt(last(S.cap), 0) },
              ]}
            >
              <Chart
                {...common}
                unit="rpm"
                label={`Wheel speed, last 3 minutes. Measured ${fmt(last(S.measured), 0, 'rpm')}, mode limit ${fmt(last(S.cap), 0, 'rpm')}.`}
                series={[S.cap, S.measured, S.setpoint]}
                specs={[
                  { label: 'mode limit', color: '--s-neutral', digits: 0, width: 1, fill: true },
                  { label: 'measured', color: '--s1', digits: 0 },
                  { label: 'setpoint', color: '--s2', digits: 0, width: 2, dash: true },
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
                label={`Wetness index, last 3 minutes. Filtered ${fmt(last(S.wetness), 2)}; wet above 0.35, dry below 0.20.`}
                series={[S.wetRaw, S.wetness]}
                specs={[
                  { label: 'raw', color: '--s-neutral', dash: true, digits: 2, width: 1 },
                  { label: 'filtered', color: '--s1', digits: 2 },
                ]}
                yRange={[0, 1]}
                refs={[
                  { value: 0.35, label: 'wet 0.35' },
                  { value: 0.2, label: 'dry 0.20', align: 'left' },
                ]}
              />
            </ChartPanel>
            <ChartPanel size="sm" title="Risk" unit="of 100" note="strip: supervisor mode" legend={[{ label: 'Risk', color: '--s1', value: fmt(last(S.risk), 0) }]}>
              <Chart
                {...common}
                unit=""
                label={`Risk index, last 3 minutes. Now ${fmt(last(S.risk), 0)} of 100; supervisor mode ${modeLabel(tm.mode.active)}.`}
                series={[S.risk]}
                specs={[{ label: 'risk', color: '--s1', digits: 0, fill: true }]}
                yRange={[0, 100]}
                modeBand={{ t: S.t, mode: S.mode, colorOf: modeColor, labelOf: modeLabel }}
              />
            </ChartPanel>
            {car && (
              <ChartPanel
                size="sm"
                title="Range ahead"
                unit="m"
                legend={[
                  { label: 'Range', color: '--s1', value: last(S.range) != null && (last(S.range) as number) >= 3.99 ? '≥ 4' : fmt(last(S.range), 2) },
                  { label: 'Stopping', color: '--s2', dash: true, value: fmt(last(S.stopDist), 2) },
                ]}
              >
                <Chart
                  {...common}
                  unit="m"
                  label={`Range ahead from the time-of-flight sensor, last 3 minutes. Now ${fmt(last(S.range), 2, 'm')}; stopping distance ${fmt(last(S.stopDist), 2, 'm')}.`}
                  series={[S.range, S.stopDist]}
                  specs={[
                    { label: 'range', color: '--s1', digits: 2 },
                    { label: 'stopping distance', color: '--s2', dash: true, digits: 2 },
                  ]}
                  yRange={[0, 5]}
                  refs={[{ value: 4, label: 'sensor limit 4 m', align: 'left', below: true }]}
                />
              </ChartPanel>
            )}
          </div>
        </div>
      </div>
      <ScrollCol cls="right">
        {car ? <CarPanel tm={tm} /> : <VehiclePanel tm={tm} readOnly={readOnly} canSend={canSend} />}
        <FactorsPanel tm={tm} />
        {tm.source === 'simulation' && <SimPanel canSend={canSend} estop={tm.drive ? undefined : { pressed: tm.vehicle.estop }} />}
      </ScrollCol>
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
