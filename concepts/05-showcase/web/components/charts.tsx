"use client";
// Small SVG charts: gradient areas, rounded bars, hover crosshair with a tooltip, legend, recessive grid.
import { useId, useRef, useState, type ReactNode } from "react";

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
const frame = (h = 260, R = 16): Frame => ({ w: 640, h, L: 54, R, T: 16, B: 36 });
const clean = (id: string) => id.replace(/[^a-zA-Z0-9]/g, "");

function Axes({ f, y, ticks, fmt, yLabel }: { f: Frame; y: (v: number) => number; ticks: number[]; fmt: (v: number) => string; yLabel?: string }) {
  return (
    <g>
      {ticks.map((t) => (
        <g key={t}>
          <line x1={f.L} x2={f.w - f.R} y1={y(t)} y2={y(t)} stroke="var(--grid)" strokeWidth={t === 0 ? 1.5 : 1} strokeDasharray={t === 0 ? undefined : "2 4"} />
          <text x={f.L - 10} y={y(t)} fontSize={10.5} fill="var(--muted)" textAnchor="end" dominantBaseline="middle" className="num mono">
            {fmt(t)}
          </text>
        </g>
      ))}
      {yLabel ? (
        <text x={f.L} y={f.T - 5} fontSize={10.5} fill="var(--muted)">
          {yLabel}
        </text>
      ) : null}
    </g>
  );
}

type TipRow = { color: string; name: string; value: string };
function Tip({ x, w, title, rows }: { x: number; w: number; title: string; rows: TipRow[] }) {
  const pct = Math.min(86, Math.max(14, (x / w) * 100));
  return (
    <div
      className="pointer-events-none absolute top-0 z-10 min-w-[120px] -translate-x-1/2 rounded-lg border border-line2 bg-bg/90 px-3 py-2 text-xs shadow-xl backdrop-blur"
      style={{ left: `${pct}%` }}
    >
      <div className="mb-1 text-[11px] text-muted">{title}</div>
      {rows.map((r) => (
        <div key={r.name} className="flex items-center gap-2">
          <span className="h-2 w-2 rounded-full" style={{ background: r.color }} />
          {r.name ? <span className="text-muted">{r.name}</span> : null}
          <span className="num mono ml-auto pl-3 font-semibold">{r.value}</span>
        </div>
      ))}
    </div>
  );
}

function Legend({ items }: { items: { name: string; color: string }[] }) {
  if (items.length < 2) return null;
  return (
    <div className="mb-2 flex flex-wrap gap-x-4 gap-y-1">
      {items.map((i) => (
        <span key={i.name} className="flex items-center gap-1.5 text-[11px] text-muted">
          <span className="h-[3px] w-3.5 rounded-full" style={{ background: i.color }} />
          {i.name}
        </span>
      ))}
    </div>
  );
}

export type BarItem = { label: string; value: number; color?: string; tip?: string };

export function Bars({ items, fmt = (v) => String(v), height = 260, yLabel, ariaLabel }: { items: BarItem[]; fmt?: (v: number) => string; height?: number; yLabel?: string; ariaLabel: string }) {
  const gid = clean(useId());
  const [hov, setHov] = useState<number | null>(null);
  const f = frame(height);
  const vals = items.map((i) => i.value);
  const lo = Math.min(0, ...vals), hi = Math.max(0, ...vals);
  const pad = (hi - lo) * 0.14 || 1;
  const ylo = lo < 0 ? lo - pad : 0, yhi = hi > 0 ? hi + pad : 0;
  const y = (v: number) => f.T + (1 - (v - ylo) / (yhi - ylo)) * (f.h - f.T - f.B);
  const slot = (f.w - f.L - f.R) / items.length;
  const bw = Math.min(60, slot * 0.56);
  const h = hov === null ? null : items[hov];
  return (
    <div className="relative">
      {h ? <Tip x={f.L + slot * (hov! + 0.5)} w={f.w} title={h.label.replace("\n", " ")} rows={[{ color: h.color ?? COLORS.blue, name: "", value: h.tip ?? fmt(h.value) }]} /> : null}
      <svg viewBox={`0 0 ${f.w} ${f.h}`} role="img" aria-label={ariaLabel} className="w-full" onMouseLeave={() => setHov(null)}>
        <defs>
          {items.map((it, i) => (
            <linearGradient key={i} id={`${gid}b${i}`} x1="0" y1="0" x2="0" y2="1">
              <stop offset="0%" style={{ stopColor: it.color ?? COLORS.blue }} stopOpacity={it.value >= 0 ? 1 : 0.45} />
              <stop offset="100%" style={{ stopColor: it.color ?? COLORS.blue }} stopOpacity={it.value >= 0 ? 0.45 : 1} />
            </linearGradient>
          ))}
        </defs>
        <Axes f={f} y={y} ticks={niceTicks(ylo, yhi)} fmt={fmt} yLabel={yLabel} />
        {items.map((it, i) => {
          const cx = f.L + slot * (i + 0.5);
          const top = Math.min(y(it.value), y(0)), hgt = Math.max(2, Math.abs(y(it.value) - y(0)));
          return (
            <g key={it.label} onMouseEnter={() => setHov(i)} opacity={hov === null || hov === i ? 1 : 0.55}>
              <rect x={cx - slot / 2} y={f.T} width={slot} height={f.h - f.T - f.B} fill="transparent" />
              <rect x={cx - bw / 2} y={top} width={bw} height={hgt} rx={6} fill={`url(#${gid}b${i})`} />
              <text x={cx} y={it.value >= 0 ? top - 7 : top + hgt + 15} fontSize={11.5} fontWeight={600} fill="var(--ink)" textAnchor="middle" className="num mono">
                {fmt(it.value)}
              </text>
              {it.label.split("\n").map((ln, k) => (
                <text key={k} x={cx} y={f.h - f.B + 17 + k * 13} fontSize={10.5} fill="var(--muted)" textAnchor="middle">
                  {ln}
                </text>
              ))}
            </g>
          );
        })}
      </svg>
    </div>
  );
}

export type Series = { name: string; color: string; ys: (number | null)[]; xs?: number[] };

// Lines over categories (xLabels) or over numeric x values (series.xs).
export function Lines({ series, xLabels, fmt = (v) => String(v), height = 260, yLabel, xLabel, ariaLabel, xFmt, zero = true }: {
  series: Series[]; xLabels?: string[]; fmt?: (v: number) => string; height?: number; yLabel?: string; xLabel?: string; ariaLabel: string; xFmt?: (v: number) => string; zero?: boolean;
}) {
  const gid = clean(useId());
  const svgRef = useRef<SVGSVGElement>(null);
  const [hx, setHx] = useState<number | null>(null);
  const f = frame(height, 112);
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
  const xv = (s: Series, i: number) => (numeric ? s.xs![i] : i);

  // end-of-line labels, kept 13 px apart
  const ends = series
    .map((s) => {
      let k = -1;
      s.ys.forEach((v, i) => { if (v !== null) k = i; });
      return k < 0 ? null : { name: s.name, x: x(xv(s, k)), y: y(s.ys[k]!) };
    })
    .filter((e): e is { name: string; x: number; y: number } => e !== null)
    .sort((a, b) => a.y - b.y);
  const labelY = new Map<string, number>();
  ends.forEach((e, i) => labelY.set(e.name, i && e.y < labelY.get(ends[i - 1].name)! + 13 ? labelY.get(ends[i - 1].name)! + 13 : e.y));

  // hover: find the data x nearest the pointer, then each series' nearest point to it
  let snap: number | null = null;
  const hits: { s: Series; i: number }[] = [];
  if (hx !== null) {
    let best = Infinity;
    for (const s of series) s.ys.forEach((v, i) => { if (v !== null && Math.abs(x(xv(s, i)) - hx) < best) { best = Math.abs(x(xv(s, i)) - hx); snap = x(xv(s, i)); } });
    for (const s of series) {
      let bi = -1, bd = Infinity;
      s.ys.forEach((v, i) => { if (v !== null && Math.abs(x(xv(s, i)) - snap!) < bd) { bd = Math.abs(x(xv(s, i)) - snap!); bi = i; } });
      if (bi >= 0 && bd < 40) hits.push({ s, i: bi });
    }
  }
  const tipTitle = hits.length ? (numeric ? (xFmt ? xFmt(xv(hits[0].s, hits[0].i)) : String(xv(hits[0].s, hits[0].i))) : xLabels![hits[0].i]) : "";

  return (
    <div className="relative">
      <Legend items={series.map((s) => ({ name: s.name, color: s.color }))} />
      <div className="relative">
        {snap !== null && hits.length ? <Tip x={snap} w={f.w} title={tipTitle} rows={hits.map((h) => ({ color: h.s.color, name: h.s.name, value: fmt(h.s.ys[h.i]!) }))} /> : null}
        <svg
          ref={svgRef}
          viewBox={`0 0 ${f.w} ${f.h}`}
          role="img"
          aria-label={ariaLabel}
          className="w-full"
          onMouseMove={(e) => {
            const r = svgRef.current!.getBoundingClientRect();
            const px = ((e.clientX - r.left) / r.width) * f.w;
            setHx(px >= f.L - 6 && px <= f.w - f.R + 6 ? px : null);
          }}
          onMouseLeave={() => setHx(null)}
        >
          <defs>
            {series.map((s, i) => (
              <linearGradient key={i} id={`${gid}a${i}`} x1="0" y1="0" x2="0" y2="1">
                <stop offset="0%" style={{ stopColor: s.color }} stopOpacity={0.28} />
                <stop offset="100%" style={{ stopColor: s.color }} stopOpacity={0} />
              </linearGradient>
            ))}
          </defs>
          <Axes f={f} y={y} ticks={niceTicks(lo, hi)} fmt={fmt} yLabel={yLabel} />
          {xticks.map((t, i) => (
            <text key={i} x={x(t)} y={f.h - f.B + 18} fontSize={10.5} fill="var(--muted)" textAnchor="middle" className="num">
              {numeric ? (xFmt ? xFmt(t) : t) : xLabels![i]}
            </text>
          ))}
          {xLabel ? (
            <text x={(f.L + f.w - f.R) / 2} y={f.h - 3} fontSize={10.5} fill="var(--muted)" textAnchor="middle">
              {xLabel}
            </text>
          ) : null}
          {snap !== null ? <line x1={snap} x2={snap} y1={f.T} y2={f.h - f.B} stroke="var(--line-2)" strokeWidth={1} /> : null}
          {series.map((s, si) => {
            const pts = s.ys.map((v, i) => (v === null ? null : ([x(xv(s, i)), y(v)] as const)));
            const real = pts.filter((p): p is readonly [number, number] => p !== null);
            const d = real.map((p, i) => `${i ? "L" : "M"}${p[0].toFixed(1)},${p[1].toFixed(1)}`).join("");
            const base = y(Math.max(lo, Math.min(hi, 0)));
            const area = series.length === 1 && real.length > 1 ? `${d}L${real[real.length - 1][0].toFixed(1)},${base}L${real[0][0].toFixed(1)},${base}Z` : "";
            const e = ends.find((q) => q.name === s.name);
            return (
              <g key={s.name} opacity={hits.length && !hits.some((h) => h.s === s) ? 0.4 : 1}>
                {area ? <path d={area} fill={`url(#${gid}a${si})`} /> : null}
                <path d={d} fill="none" stroke={s.color} strokeWidth={2.25} strokeLinejoin="round" strokeLinecap="round" />
                {s.ys.length <= 40
                  ? pts.map((p, i) => (p ? <circle key={i} cx={p[0]} cy={p[1]} r={3} fill="var(--panel)" stroke={s.color} strokeWidth={1.75} /> : null))
                  : null}
                {hits.filter((h) => h.s === s).map((h) => (
                  <circle key="h" cx={x(xv(s, h.i))} cy={y(s.ys[h.i]!)} r={5} fill={s.color} stroke="var(--panel)" strokeWidth={2} />
                ))}
                {e && series.length > 1 ? (
                  <text x={e.x + 9} y={labelY.get(s.name) ?? e.y} fontSize={10.5} fill="var(--ink)" dominantBaseline="middle">
                    {s.name}
                  </text>
                ) : null}
              </g>
            );
          })}
        </svg>
      </div>
    </div>
  );
}

export function Card({ title, note, children, wide }: { title: string; note?: ReactNode; children: ReactNode; wide?: boolean }) {
  return (
    <section className={`card p-5 ${wide ? "lg:col-span-2" : ""}`}>
      <h3 className="text-[15px] font-semibold tracking-tight">{title}</h3>
      {note ? <p className="mt-1.5 mb-4 text-xs leading-relaxed text-muted">{note}</p> : <div className="mb-4" />}
      {children}
    </section>
  );
}
