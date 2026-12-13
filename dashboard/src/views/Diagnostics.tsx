import type { Gateway, Processes, Telemetry } from '../types';
import { CarPanel, ForecastPanel, SensorsPanel, SurfaceDetailPanel, VehiclePanel } from '../components/panels';
import { CHANNEL_LABEL, fmtUs } from '../util';
import { StatusLabel } from '../components/StatusIcon';
import { store } from '../store';

const ROWS: [keyof Telemetry['timing'], string, string][] = [
  ['jitter_us', 'Release jitter', '|actual wake − ideal period|'],
  ['wake_latency_us', 'Wake latency', 'timer expiry to thread running'],
  ['exec_us', 'Cycle execution', 'hazard + supervisor + control'],
  ['sensor_to_decision_us', 'Sensor → decision', 'frame received to command computed'],
  ['decision_to_tx_us', 'Decision → transmit', 'command computed to UART write'],
  ['link_rtt_us', 'Link round trip', 'command sent to MCU echo'],
  ['cpu_us', 'Control CPU per cycle', 'thread CPU clock, same cycle'],
];

/** Engineering detail. The Live view keeps what the operator needs to drive;
 *  everything behind it (counters, PWM, corrections, forecast) is here. */
export function Diagnostics({ tm, gw }: { tm: Telemetry; gw: Gateway | null }) {
  const T = tm.timing;
  return (
    <div class="page">
      <div class="page-grid">
        {tm.car && <CarPanel tm={tm} detail />}
        {tm.drive && <VehiclePanel tm={tm} readOnly={tm.source === 'replay'} canSend={false} />}
        <SurfaceDetailPanel tm={tm} />
        <SensorsPanel tm={tm} />
        <ForecastPanel tm={tm} gw={gw} />
        <section class="section">
          <h2 class="section-title">
            <span>Control-loop timing</span>
            <span class="aside">
              {T.measured ? `${T.cycles} cycles · deadline ${fmtUs(T.deadline_us)}` : 'not measured'}
            </span>
          </h2>
          {!T.measured ? (
            <p class="note">
              Timing is only measured on a real-time runtime (sg-controld on QNX). The simulator runs on simulated time, so any number here would be
              meaningless; none is shown. Link round trip below is modelled from the simulated UART and is labelled as such.
            </p>
          ) : (
            <p class="note">
              Deadline misses: <span class={T.deadline_misses ? 'st-crit' : ''}>{T.deadline_misses}</span>
              {T.skipped_slots ? <> (of which {T.skipped_slots} skipped release slots)</> : null}
              {T.timer_rephases ? <> · release timer re-armed {T.timer_rephases}× after losing phase</> : null} · scheduling {tm.runtime.sched}
              {T.process_cpu_pct != null && <> · controller process CPU {T.process_cpu_pct.toFixed(1)}% of one core</>}
            </p>
          )}
          <table class="grid" style={{ marginTop: '8px' }}>
            <thead>
              <tr>
                <th>Metric</th>
                <th class="r">n</th>
                <th class="r">p50</th>
                <th class="r">p95</th>
                <th class="r">p99</th>
                <th class="r">max</th>
              </tr>
            </thead>
            <tbody>
              {ROWS.map(([k, label, hint]) => {
                const s = (T[k] ?? { n: 0, min: 0, p50: 0, p95: 0, p99: 0, max: 0, mean: 0 }) as Telemetry['timing']['jitter_us'];
                const show = s.n > 0 && (T.measured || k === 'link_rtt_us');
                return (
                  <tr key={k}>
                    <td title={hint}>
                      {label}
                      {k === 'link_rtt_us' && !T.measured && s.n > 0 && <span class="prov" style={{ marginLeft: '6px' }}>modelled</span>}
                    </td>
                    <td class="r num">{show ? s.n : '—'}</td>
                    <td class="r num">{show ? fmtUs(s.p50) : '—'}</td>
                    <td class="r num">{show ? fmtUs(s.p95) : '—'}</td>
                    <td class="r num">{show ? fmtUs(s.p99) : '—'}</td>
                    <td class="r num">{show ? fmtUs(s.max) : '—'}</td>
                  </tr>
                );
              })}
            </tbody>
          </table>
          <div class="btn-row">
            <button class="btn" onClick={() => store.send({ cmd: 'reset_timing' })} disabled={tm.source === 'replay'}>
              Reset statistics
            </button>
          </div>
        </section>
        <section class="section">
          <h2 class="section-title">
            <span>Runtime</span>
          </h2>
          <dl class="kv">
            <dt>Platform</dt>
            <dd>{tm.runtime.platform}</dd>
            <dt>Process</dt>
            <dd class="mono">{tm.runtime.process}</dd>
            <dt>Scheduling</dt>
            <dd class="mono">{tm.runtime.sched}</dd>
            <dt>Scenario</dt>
            <dd>{tm.runtime.scenario || '—'}</dd>
            <dt>Data source</dt>
            <dd>{tm.source}</dd>
            <dt>Control cycles</dt>
            <dd class="num">{tm.cycle}</dd>
          </dl>
        </section>
        <ProcessPanel p={store.state.processes} source={tm.source} />
        <section class="section">
          <h2 class="section-title">
            <span>Channel validation counters</span>
          </h2>
          <table class="grid">
            <thead>
              <tr>
                <th>Channel</th>
                <th>Health</th>
                <th class="r">Accepted</th>
                <th class="r">Spike</th>
                <th class="r">Range</th>
                <th class="r">Invalid</th>
              </tr>
            </thead>
            <tbody>
              {tm.channels.map((c) => (
                <tr key={c.id}>
                  <td>{CHANNEL_LABEL[c.id] ?? c.id}</td>
                  <td>
                    <StatusLabel status={c.health === 'ok' ? 'ok' : c.health === 'missing' ? 'muted' : c.health === 'suspect' ? 'warn' : c.health === 'stale' ? 'serious' : 'crit'}>{c.health}</StatusLabel>
                  </td>
                  <td class="r num">{c.accepted}</td>
                  <td class="r num">{c.rejected_spike}</td>
                  <td class="r num">{c.rejected_range}</td>
                  <td class="r num">{c.invalid}</td>
                </tr>
              ))}
            </tbody>
          </table>
        </section>
        <section class="section">
          <h2 class="section-title">
            <span>Motor-controller link counters</span>
            <span class="aside">UART · COBS framing · CRC-16</span>
          </h2>
          <dl class="kv">
            <dt>Frames OK</dt>
            <dd class="num">{tm.link.frames_ok}</dd>
            <dt>CRC errors</dt>
            <dd class="num">{tm.link.crc_errors}</dd>
            <dt>Framing errors</dt>
            <dd class="num">{tm.link.framing_errors}</dd>
            <dt>Sequence gaps</dt>
            <dd class="num">{tm.link.seq_gaps}</dd>
            <dt>Losses</dt>
            <dd class="num">{tm.link.losses}</dd>
            <dt>Last loss detected after</dt>
            <dd class="num">{tm.link.last_loss_detect_ms ? `${tm.link.last_loss_detect_ms} ms` : '—'}</dd>
          </dl>
          {tm.source !== 'replay' && (
            <div class="btn-row">
              <button class="btn" onClick={() => store.send(tm.source === 'simulation' ? { cmd: 'fault', target: 'link', kind: 'disconnect', duration_s: 2 } : { cmd: 'inject_link_drop', duration_ms: 2000 })}>
                Drop link for 2 s
              </button>
            </div>
          )}
        </section>
      </div>
    </div>
  );
}

// sg-supervisor's view of the QNX processes: who is running, how often each
// was restarted, and why the last one ended. Only the QNX runtime has this.
function ProcessPanel({ p, source }: { p: Processes | null; source: Telemetry['source'] }) {
  const aside = p?.supervisor ? (p.run_as_uid != null && p.run_as_uid >= 0 ? `sg-supervisor · services as uid ${p.run_as_uid}` : 'sg-supervisor') : '';
  return (
    <section class="section">
      <h2 class="section-title">
        <span>QNX processes</span>
        <span class="aside">{aside}</span>
      </h2>
      {!p ? (
        <p class="note">
          {source === 'hardware' || source === 'simcar'
            ? 'Waiting for the process table from sg-telemetryd.'
            : 'Process supervision belongs to the QNX runtime (sg-supervisor restarts a crashed or hung process). The simulator is one process, so there is nothing to show.'}
        </p>
      ) : !p.supervisor ? (
        <p class="note">The runtime was started without sg-supervisor: a crashed or hung controller would not be restarted. The car's MCU watchdog still stops the wheels.</p>
      ) : (
        <table class="grid">
          <thead>
            <tr>
              <th>Process</th>
              <th>State</th>
              <th class="r">PID</th>
              <th class="r">Up</th>
              <th class="r">Restarts</th>
              <th class="r">Hangs</th>
              <th class="r">Heartbeat</th>
              <th class="r" title="Last failure detected until the service was back (sg-controld: first new control cycle)">Recovery</th>
              <th>Last exit</th>
            </tr>
          </thead>
          <tbody>
            {(p.procs ?? []).map((r) => {
              const late = r.heartbeat_age_ms != null && r.heartbeat_age_ms > 100;
              return (
                <tr key={r.name}>
                  <td class="mono">{r.name}</td>
                  <td>
                    {r.pid > 0 ? (
                      <StatusLabel status={late ? 'warn' : 'ok'}>{late ? 'late heartbeat' : 'running'}</StatusLabel>
                    ) : (
                      <StatusLabel status={r.critical ? 'crit' : 'serious'}>restarting</StatusLabel>
                    )}
                  </td>
                  <td class="r num">{r.pid > 0 ? r.pid : '—'}</td>
                  <td class="r num">{r.up_s != null ? `${r.up_s.toFixed(0)} s` : '—'}</td>
                  <td class={`r num${r.restarts ? ' st-serious' : ''}`}>{r.restarts}</td>
                  <td class={`r num${r.hangs ? ' st-crit' : ''}`}>{r.hangs}</td>
                  <td class="r num">{r.heartbeat_age_ms != null ? `${r.heartbeat_age_ms} ms` : '—'}</td>
                  <td class="r num">{r.recovery_ms != null ? `${r.recovery_ms} ms` : '—'}</td>
                  <td>{r.last_exit ?? '—'}</td>
                </tr>
              );
            })}
          </tbody>
        </table>
      )}
    </section>
  );
}
