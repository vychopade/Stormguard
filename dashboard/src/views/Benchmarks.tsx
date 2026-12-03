// Benchmarks are produced offline by scripts/bench/ on the QNX target and
// committed under benchmarks/results/. Nothing has been measured yet, so this
// view says so instead of showing example numbers.
import type { Telemetry } from '../types';
import { fmtUs } from '../util';

export function Benchmarks({ tm }: { tm: Telemetry | null }) {
  const T = tm?.timing;
  return (
    <div class="page">
      <div class="page-grid single">
        <section class="section">
          <h2 class="section-title">
            <span>Scheduling comparison</span>
            <span class="aside">no results recorded</span>
          </h2>
          <p class="body-text">
            No benchmark results exist yet. They can only be produced on the Raspberry Pi running QNX 8.0, because the comparison is about the QNX
            scheduler: the control loop runs with <span class="mono">SCHED_FIFO</span> at priority 40 and then with{' '}
            <span class="mono">SCHED_OTHER</span>, each with and without <span class="mono">sg-load</span> competing at priority 30.
          </p>
          <ol class="body-text steps">
            <li>
              Build for the target: <code>scripts/build_qnx.sh</code>
            </li>
            <li>
              Copy the binaries and <code>scripts/bench/run_matrix.sh</code> to the Pi and run it
            </li>
            <li>
              Copy <code>results/</code> back to <code>benchmarks/results/</code> and run <code>scripts/bench/report.py benchmarks/results</code>
            </li>
          </ol>
          <p class="note">Each run records 60 000 cycles (20 minutes at 50 Hz) and reports median, p95, p99 and max jitter and execution time.</p>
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
