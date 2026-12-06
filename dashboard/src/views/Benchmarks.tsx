// Benchmarks are produced offline by scripts/bench/ on the QNX target and
// committed under benchmarks/results/. This view shows the latest committed
// Pi run (src/data/pi-benchmarks.json, generated from its summary.json) with
// its label and conditions, next to the live timing of the connected runtime.
import type { Telemetry } from '../types';
import { fmtUs } from '../util';
import pi from '../data/pi-benchmarks.json';

const us = (v: number) => `${v.toFixed(1)}`;

export function Benchmarks({ tm }: { tm: Telemetry | null }) {
  const T = tm?.timing;
  const misses = pi.rows.reduce((n, r) => n + r.misses, 0);
  return (
    <div class="page">
      <div class="page-grid single">
        <section class="section">
          <h2 class="section-title">
            <span>Scheduling comparison</span>
            <span class="aside">
              {pi.label} · {pi.date}
            </span>
          </h2>
          <p class="body-text">
            The control loop at <span class="mono">SCHED_FIFO</span> 40, at <span class="mono">SCHED_OTHER</span> and at FIFO 20, idle and with{' '}
            <span class="mono">sg-load</span> competing. {pi.rows.length} configurations, {pi.seconds_per_config} s each at 50 Hz:{' '}
            {misses === 0 ? 'no deadline misses in any of them.' : `${misses} deadline misses in total.`}
          </p>
          <table class="grid" style={{ marginTop: '8px' }}>
            <thead>
              <tr>
                <th>Configuration</th>
                <th class="r">Cycles</th>
                <th class="r">Wake latency p50 / p99 / max (µs)</th>
                <th class="r">Period jitter p50 / p99 / max (µs)</th>
                <th class="r">Exec p99 (µs)</th>
                <th class="r">Deadline misses</th>
              </tr>
            </thead>
            <tbody>
              {pi.rows.map((r) => (
                <tr key={r.id}>
                  <td>{r.label}</td>
                  <td class="r">{r.cycles}</td>
                  <td class="r">
                    {us(r.wake_us.p50)} / {us(r.wake_us.p99)} / {us(r.wake_us.max)}
                  </td>
                  <td class="r">
                    {us(r.jitter_us.p50)} / {us(r.jitter_us.p99)} / {us(r.jitter_us.max)}
                  </td>
                  <td class="r">{us(r.exec_p99_us)}</td>
                  <td class="r">{r.misses}</td>
                </tr>
              ))}
            </tbody>
          </table>
          <p class="note">
            {pi.board}. Car {pi.car}. Load {pi.load}. Message passing: ping p99 {pi.ipc.ping_p99_us.idle} µs idle,{' '}
            {pi.ipc.ping_p99_us.load} µs under load; snapshot p99 {pi.ipc.snapshot_p99_us.idle} / {pi.ipc.snapshot_p99_us.load} µs;{' '}
            {pi.ipc.errors} errors. Finite runs: typical and tail latency, not a proven worst case. Raw data:{' '}
            <code>{pi.folder}</code>.
          </p>
        </section>
        <section class="section">
          <h2 class="section-title">
            <span>Live run</span>
            <span class="aside">{T?.measured ? tm!.runtime.sched : 'not measured'}</span>
          </h2>
          {T?.measured ? (
            <dl class="kv">
              <dt>Cycles</dt>
              <dd class="num">{T.cycles}</dd>
              <dt>Jitter p50 / p99 / max</dt>
              <dd class="num">
                {fmtUs(T.jitter_us.p50)} / {fmtUs(T.jitter_us.p99)} / {fmtUs(T.jitter_us.max)}
              </dd>
              <dt>Deadline misses</dt>
              <dd class="num">{T.deadline_misses}</dd>
            </dl>
          ) : (
            <p class="note">The connected runtime does not measure timing{tm ? ` (${tm.runtime.process}, ${tm.source})` : ''}.</p>
          )}
        </section>
      </div>
    </div>
  );
}
