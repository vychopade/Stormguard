// Thin uPlot wrapper: one y-axis per chart, fixed time window, crosshair
// tooltip, optional horizontal reference lines and a mode strip.
import { useEffect, useRef } from 'preact/hooks';
import uPlot from 'uplot';
import { cssVar, fmtClock } from '../util';

export interface SeriesSpec {
  label: string;
  color: string; // CSS variable name, e.g. --s1
  dash?: boolean;
  digits?: number;
  width?: number; // px, default 2 (1.25 when dashed)
  fill?: boolean; // shade the area under the line (used for limits)
}
export interface RefLine {
  value: number;
  label: string;
  color?: string; // CSS variable name
}
export interface ModeBand {
  t: number[];
  mode: string[];
  colorOf: (mode: string) => string; // CSS variable name
}

interface Props {
  t: number[];
  series: (number | null)[][];
  specs: SeriesSpec[];
  yRange?: [number | null, number | null];
  minSpan?: number;
  window: number;
  refs?: RefLine[];
  modeBand?: ModeBand;
  unit: string;
  themeKey: string;
}

const STRIP_H = 5;

function withAlpha(color: string, a: number): string {
  const m = /^#([0-9a-f]{6})$/i.exec(color);
  if (!m) return color;
  const n = parseInt(m[1], 16);
  return `rgba(${(n >> 16) & 255}, ${(n >> 8) & 255}, ${n & 255}, ${a})`;
}

export function Chart(p: Props) {
  const host = useRef<HTMLDivElement>(null);
  const plot = useRef<uPlot | null>(null);
  const tip = useRef<HTMLDivElement | null>(null);
  const live = useRef(p);
  live.current = p;

  // (Re)create on theme or series-shape change.
  useEffect(() => {
    const el = host.current!;
    const grid = cssVar('--grid');
    const axisText = cssVar('--text-3');
    const rule = cssVar('--rule-strong');
    const font = `11px ${cssVar('--font-sans') || 'sans-serif'}`;

    const yRange: uPlot.Range.Function = (_u, dmin, dmax) => {
      const [fmin, fmax] = live.current.yRange ?? [null, null];
      let lo = fmin ?? dmin;
      let hi = fmax ?? dmax;
      for (const r of live.current.refs ?? []) {
        if (fmin == null) lo = Math.min(lo, r.value);
        if (fmax == null) hi = Math.max(hi, r.value);
      }
      if (!Number.isFinite(lo) || !Number.isFinite(hi)) return [0, 1];
      const span = Math.max(hi - lo, live.current.minSpan ?? 1);
      const mid = (hi + lo) / 2;
      if (fmin == null) lo = Math.min(lo, mid - span / 2) - span * 0.08;
      if (fmax == null) hi = Math.max(hi, mid + span / 2) + span * 0.08;
      return [lo, hi];
    };

    const drawExtras = (u: uPlot) => {
      const ctx = u.ctx;
      const { left, top, width, height } = u.bbox;
      const pr = devicePixelRatio;
      ctx.save();
      for (const r of live.current.refs ?? []) {
        const y = Math.round(u.valToPos(r.value, 'y', true)) + 0.5;
        if (y < top || y > top + height) continue;
        // Label sits at the right end on the panel colour; the dotted line
        // stops short of it so the text is never struck through.
        ctx.font = `${11 * pr}px ${cssVar('--font-sans')}`;
        const tw = ctx.measureText(r.label).width;
        const pad = 4 * pr;
        const lx = left + width - tw - pad;
        ctx.strokeStyle = cssVar(r.color ?? '--text-3');
        ctx.setLineDash([2 * pr, 3 * pr]);
        ctx.lineWidth = pr;
        ctx.beginPath();
        ctx.moveTo(left, y);
        ctx.lineTo(lx - pad, y);
        ctx.stroke();
        ctx.setLineDash([]);
        ctx.fillStyle = cssVar('--panel');
        ctx.fillRect(lx - 2 * pr, y - 7 * pr, tw + 4 * pr, 14 * pr);
        ctx.fillStyle = cssVar('--text-2');
        ctx.textAlign = 'left';
        ctx.textBaseline = 'middle';
        ctx.fillText(r.label, lx, y);
        ctx.textBaseline = 'alphabetic';
      }
      const mb = live.current.modeBand;
      if (mb && mb.t.length) {
        const y0 = top + height - STRIP_H * pr;
        let start = 0;
        for (let i = 1; i <= mb.t.length; i++) {
          if (i === mb.t.length || mb.mode[i] !== mb.mode[start]) {
            const x0 = Math.max(left, u.valToPos(mb.t[start], 'x', true));
            const x1 = Math.min(left + width, u.valToPos(i < mb.t.length ? mb.t[i] : mb.t[i - 1], 'x', true));
            if (x1 > x0) {
              ctx.fillStyle = cssVar(mb.colorOf(mb.mode[start]));
              ctx.fillRect(x0, y0, x1 - x0, STRIP_H * pr);
            }
            start = i;
          }
        }
      }
      ctx.restore();
    };

    const tipEl = document.createElement('div');
    tipEl.className = 'u-tip';
    tipEl.style.display = 'none';
    tip.current = tipEl;

    const opts: uPlot.Options = {
      width: Math.max(el.clientWidth, 100),
      height: Math.max(el.clientHeight, 60),
      legend: { show: false },
      padding: [6, 28, 0, 0],
      // Shared cursor: hovering one chart shows the same instant on all four.
      cursor: { drag: { x: false, y: false }, points: { size: 6 }, sync: { key: 'sg-live' } },
      scales: { x: { time: false }, y: { range: yRange } },
      axes: [
        {
          stroke: axisText, font, size: 22, gap: 2,
          grid: { show: false }, ticks: { stroke: rule, width: 1, size: 4 },
          values: (_u, vals) => vals.map((v) => fmtClock(v)),
        },
        {
          stroke: axisText, font, size: 40, gap: 6,
          grid: { stroke: grid, width: 1 }, ticks: { show: false },
        },
      ],
      series: [
        {},
        ...p.specs.map((s) => ({
          label: s.label,
          stroke: cssVar(s.color),
          width: s.width ?? (s.dash ? 1.25 : 2),
          fill: s.fill ? withAlpha(cssVar(s.color), 0.12) : undefined,
          dash: s.dash ? [5, 4] : undefined,
          spanGaps: false,
          points: { show: false },
        })),
      ],
      hooks: {
        draw: [drawExtras],
        setCursor: [
          (u) => {
            const idx = u.cursor.idx;
            const t = tip.current!;
            if (idx == null || u.cursor.left == null || u.cursor.left < 0) {
              t.style.display = 'none';
              return;
            }
            const lp = live.current;
            const rows = lp.specs
              .map((s, i) => {
                const v = u.data[i + 1][idx];
                const val = v == null ? '—' : (v as number).toFixed(s.digits ?? 1);
                return `<div><span class="tip-sw" style="background:${cssVar(s.color)}"></span>${s.label} <b>${val}</b></div>`;
              })
              .join('');
            const mode = lp.modeBand ? `<div class="tip-mode">mode ${lp.modeBand.mode[idx] ?? '—'}</div>` : '';
            t.innerHTML = `<div class="tip-t">t ${fmtClock(u.data[0][idx] as number)}</div>${rows}${mode}`;
            t.style.display = 'block';
            const x = u.cursor.left + u.over.offsetLeft;
            const flip = x > u.over.clientWidth * 0.6;
            t.style.left = flip ? '' : `${x + 12}px`;
            t.style.right = flip ? `${el.clientWidth - x + 12}px` : '';
            t.style.top = `${u.over.offsetTop + 4}px`;
          },
        ],
      },
    };
    const u = new uPlot(opts, [p.t, ...p.series] as uPlot.AlignedData, el);
    el.appendChild(tipEl);
    plot.current = u;
    const ro = new ResizeObserver(() => {
      if (el.clientWidth > 0 && el.clientHeight > 0) u.setSize({ width: el.clientWidth, height: el.clientHeight });
    });
    ro.observe(el);
    return () => {
      ro.disconnect();
      u.destroy();
      tipEl.remove();
      plot.current = null;
    };
  }, [p.themeKey, p.specs.length]);

  // Push new data every render.
  useEffect(() => {
    const u = plot.current;
    if (!u) return;
    u.setData([p.t, ...p.series] as uPlot.AlignedData, false);
    const last = p.t.length ? p.t[p.t.length - 1] : 0;
    const lo = Math.max(0, last - p.window);
    u.setScale('x', { min: lo, max: Math.max(lo + p.window, last) });
  });

  return <div class="chart-body" ref={host} />;
}
