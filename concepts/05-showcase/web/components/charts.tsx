// Small SVG charts, rendered on the server. Thin marks, one axis, direct labels, native hover tooltips.
import type { ReactNode } from "react";

export const COLORS = { gray: "var(--muted)", orange: "var(--warn)", blue: "var(--accent)", green: "var(--buy)", red: "var(--sell)" };

function niceTicks(lo: number, hi: number, n = 5): number[] {
  if (hi === lo) return [lo];
  const raw = (hi - lo) / n;
  const mag = Math.pow(10, Math.floor(Math.log10(raw)));
  const step = [1, 2, 2.5, 5, 10].map((m) => m * mag).find((s) => s >= raw) ?? raw;
  const out: number[] = [];
  for (let v = Math.ceil(lo / step) * step; v <= hi + 1e-9; v += step) out.push(Math.abs(v) < 1e-12 ? 0 : v);
  return out;
}

type Frame = { w: number; h: number; L: number; R: number; T: number; B: number };
const frame = (h = 260, w = 640, R = 16): Frame => ({ w, h, L: 52, R, T: 14, B: 34 });

function Axes({ f, y, ticks, fmt, yLabel }: { f: Frame; y: (v: number) => number; ticks: number[]; fmt: (v: number) => string; yLabel?: string }) {
  return (
    <g>
      {ticks.map((t) => (
        <g key={t}>
          <line x1={f.L} x2={f.w - f.R} y1={y(t)} y2={y(t)} stroke="var(--grid)" strokeWidth={t === 0 ? 1.5 : 1} />
          <text x={f.L - 8} y={y(t)} fontSize={11} fill="var(--muted)" textAnchor="end" dominantBaseline="middle" className="num">
            {fmt(t)}
          </text>
        </g>
      ))}
      {yLabel ? (
        <text x={4} y={f.T - 2} fontSize={11} fill="var(--muted)">
          {yLabel}
        </text>
      ) : null}
    </g>
  );
}

export type BarItem = { label: string; value: number; color?: string; tip?: string };

export function Bars({ items, fmt = (v) => String(v), height = 260, yLabel, ariaLabel }: { items: BarItem[]; fmt?: (v: number) => string; height?: number; yLabel?: string; ariaLabel: string }) {
  const f = frame(height);
  const vals = items.map((i) => i.value);
  const lo = Math.min(0, ...vals), hi = Math.max(0, ...vals);
  const pad = (hi - lo) * 0.12 || 1;
  const ylo = lo < 0 ? lo - pad : 0, yhi = hi > 0 ? hi + pad : 0;
  const y = (v: number) => f.T + (1 - (v - ylo) / (yhi - ylo)) * (f.h - f.T - f.B);
  const slot = (f.w - f.L - f.R) / items.length;
  const bw = Math.min(56, slot * 0.55);
  return (
    <svg viewBox={`0 0 ${f.w} ${f.h}`} role="img" aria-label={ariaLabel} className="w-full">
      <Axes f={f} y={y} ticks={niceTicks(ylo, yhi)} fmt={fmt} yLabel={yLabel} />
      {items.map((it, i) => {
        const cx = f.L + slot * (i + 0.5);
        const top = Math.min(y(it.value), y(0)), hgt = Math.max(2, Math.abs(y(it.value) - y(0)));
        return (
          <g key={it.label}>
            <rect x={cx - bw / 2} y={top} width={bw} height={hgt} rx={5} fill={it.color ?? COLORS.blue}>
              <title>{it.tip ?? `${it.label}: ${fmt(it.value)}`}</title>
            </rect>
            <text x={cx} y={it.value >= 0 ? top - 6 : top + hgt + 14} fontSize={12} fill="var(--ink)" textAnchor="middle" className="num">
              {fmt(it.value)}
            </text>
            {it.label.split("\n").map((ln, k) => (
              <text key={k} x={cx} y={f.h - f.B + 16 + k * 13} fontSize={11} fill="var(--muted)" textAnchor="middle">
                {ln}
              </text>
            ))}
          </g>
        );
      })}
    </svg>
  );
}

export type Series = { name: string; color: string; ys: (number | null)[]; xs?: number[] };

// Lines over categories (xLabels) or over numeric x values (series.xs).
export function Lines({ series, xLabels, fmt = (v) => String(v), height = 260, yLabel, xLabel, ariaLabel, xFmt, zero = true }: {
  series: Series[]; xLabels?: string[]; fmt?: (v: number) => string; height?: number; yLabel?: string; xLabel?: string; ariaLabel: string; xFmt?: (v: number) => string; zero?: boolean;
}) {
  const f = frame(height, 640, 120);
  const all = series.flatMap((s) => s.ys.filter((v): v is number => v !== null));
  let lo = Math.min(...all), hi = Math.max(...all);
  if (zero) { lo = Math.min(lo, 0); hi = Math.max(hi, 0); }
  const pad = (hi - lo) * 0.1 || 1;
  lo -= pad; hi += pad;
  const y = (v: number) => f.T + (1 - (v - lo) / (hi - lo)) * (f.h - f.T - f.B);
  const numeric = !xLabels;
  const xsAll = numeric ? series.flatMap((s) => s.xs ?? []) : [];
  const xmin = numeric ? Math.min(...xsAll) : 0, xmax = numeric ? Math.max(...xsAll) : (xLabels?.length ?? 1) - 1;
  const x = (v: number) => f.L + ((v - xmin) / (xmax - xmin || 1)) * (f.w - f.L - f.R);
  const xticks = numeric ? niceTicks(xmin, xmax, 6) : (xLabels ?? []).map((_, i) => i);
  // End-of-line labels: keep them at least 13 px apart so close series stay readable.
  const ends = series
    .map((s) => {
      const pts = s.ys.map((v, i) => (v === null ? null : { x: x(numeric ? s.xs![i] : i), y: y(v) }));
      return { name: s.name, last: [...pts].reverse().find(Boolean) ?? null };
    })
    .filter((e) => e.last)
    .sort((a, b) => a.last!.y - b.last!.y);
  const labelY = new Map<string, number>();
  ends.forEach((e, i) => labelY.set(e.name, i && e.last!.y < labelY.get(ends[i - 1].name)! + 13 ? labelY.get(ends[i - 1].name)! + 13 : e.last!.y));
  return (
    <svg viewBox={`0 0 ${f.w} ${f.h}`} role="img" aria-label={ariaLabel} className="w-full">
      <Axes f={f} y={y} ticks={niceTicks(lo, hi)} fmt={fmt} yLabel={yLabel} />
      {xticks.map((t, i) => (
        <text key={i} x={x(t)} y={f.h - f.B + 16} fontSize={11} fill="var(--muted)" textAnchor="middle">
          {numeric ? (xFmt ? xFmt(t) : t) : xLabels![i]}
        </text>
      ))}
      {xLabel ? (
        <text x={(f.L + f.w - f.R) / 2} y={f.h - 4} fontSize={11} fill="var(--muted)" textAnchor="middle">
          {xLabel}
        </text>
      ) : null}
      {series.map((s) => {
        const pts = s.ys.map((v, i) => (v === null ? null : ([x(numeric ? s.xs![i] : i), y(v), v] as const)));
        const d = pts.filter(Boolean).map((p, i) => `${i ? "L" : "M"}${p![0].toFixed(1)},${p![1].toFixed(1)}`).join("");
        const last = [...pts].reverse().find(Boolean);
        return (
          <g key={s.name}>
            <path d={d} fill="none" stroke={s.color} strokeWidth={2} strokeLinejoin="round" />
            {s.ys.length <= 40
              ? pts.map((p, i) =>
                  p ? (
                    <circle key={i} cx={p[0]} cy={p[1]} r={3.5} fill="var(--panel)" stroke={s.color} strokeWidth={2}>
                      <title>{`${s.name}: ${fmt(p[2])}`}</title>
                    </circle>
                  ) : null,
                )
              : null}
            {last ? (
              <text x={last[0] + 8} y={labelY.get(s.name) ?? last[1]} fontSize={11} fill="var(--ink)" dominantBaseline="middle">
                {s.name}
              </text>
            ) : null}
          </g>
        );
      })}
    </svg>
  );
}

export function Card({ title, note, children, wide }: { title: string; note?: ReactNode; children: ReactNode; wide?: boolean }) {
  return (
    <section className={`card p-5 ${wide ? "lg:col-span-2" : ""}`}>
      <h3 className="text-[15px] font-semibold">{title}</h3>
      {note ? <p className="mt-1.5 mb-4 text-xs leading-relaxed text-muted">{note}</p> : <div className="mb-4" />}
      {children}
    </section>
  );
}
