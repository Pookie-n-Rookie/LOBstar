// Canvas drawing for the live view. Every function reads the EngineStore directly; nothing here touches React.
import type { EngineStore } from "./engine";

export type Theme = {
  bg: string;
  ink: string;
  muted: string;
  buy: string;
  sell: string;
  accent: string;
  warn: string;
  grid: string;
};

export function readTheme(): Theme {
  const cs = getComputedStyle(document.documentElement);
  const v = (n: string, d: string) => cs.getPropertyValue(n).trim() || d;
  return {
    bg: v("--bg", "#0d1117"),
    ink: v("--ink", "#e6edf3"),
    muted: v("--muted", "#8b98a8"),
    buy: v("--buy", "#3fb27f"),
    sell: v("--sell", "#e5604d"),
    accent: v("--accent", "#4c8dff"),
    warn: v("--warn", "#e0a030"),
    grid: v("--grid", "#1e2631"),
  };
}

const SANS = '"Inter Variable", ui-sans-serif, system-ui, sans-serif';
const MONOF = '"JetBrains Mono Variable", ui-monospace, Consolas, monospace';
const FONT = `12px ${SANS}`;
const MONO = `11.5px ${MONOF}`;

// A colour at a given opacity, usable in canvas gradients (CSS color-mix).
const alpha = (c: string, pct: number) => `color-mix(in srgb, ${c} ${pct}%, transparent)`;

function areaUnder(ctx: CanvasRenderingContext2D, color: string, top: number, bottom: number, topPct = 26) {
  const g = ctx.createLinearGradient(0, top, 0, bottom);
  g.addColorStop(0, alpha(color, topPct));
  g.addColorStop(1, alpha(color, 0));
  return g;
}

export function fmtNs(ns: number): string {
  if (ns >= 1e6) return (ns / 1e6).toFixed(1) + " ms";
  if (ns >= 1e3) return (ns / 1e3).toFixed(1) + " µs";
  return ns.toFixed(0) + " ns";
}

function waiting(ctx: CanvasRenderingContext2D, w: number, h: number, th: Theme, text: string) {
  ctx.fillStyle = th.muted;
  ctx.font = FONT;
  ctx.textAlign = "center";
  ctx.fillText(text, w / 2, h / 2);
  ctx.textAlign = "left";
}

// ---- 1. the touch: best bid and ask, with our queue position ------------------------------------------------------

export function drawBook(ctx: CanvasRenderingContext2D, w: number, h: number, s: EngineStore, th: Theme) {
  const t = s.latest;
  const hello = s.hello;
  if (!t || !hello || !t.valid) return waiting(ctx, w, h, th, "waiting for data");
  const lot = hello.lot_btc;
  const px = (ticks: number) => (ticks * hello.tick_usd).toFixed(1);
  const pad = 14;
  const barW = w - pad * 2;
  const maxSize = Math.max(t.bq, t.aq, 1) * 1.15 + Math.max(t.b[3], t.a[3]);

  const side = (label: string, y: number, price: number, size: number, q: typeof t.b, color: string) => {
    ctx.font = `600 13px ${SANS}`;
    ctx.fillStyle = color;
    ctx.fillText(label, pad, y);
    ctx.font = `600 22px ${MONOF}`;
    ctx.fillStyle = th.ink;
    ctx.fillText(px(price), pad + 44, y + 1);
    ctx.font = FONT;
    ctx.fillStyle = th.muted;
    ctx.textAlign = "right";
    ctx.fillText((size * lot).toFixed(3) + " BTC shown", w - pad, y);
    ctx.textAlign = "left";

    // bar: others ahead of us | our order | others behind us
    const by = y + 12;
    const bh = 18;
    const scale = barW / maxSize;
    const open = q[0] === 1 && q[1] === 1;
    const atBest = open && q[2] === price;
    ctx.fillStyle = th.grid;
    ctx.fillRect(pad, by, barW, bh);
    let x = pad;
    if (atBest) {
      const ahead = Math.min(q[4], size);
      ctx.fillStyle = th.muted;
      ctx.globalAlpha = 0.55;
      ctx.fillRect(x, by, ahead * scale, bh);
      x += ahead * scale;
      ctx.globalAlpha = 1;
      ctx.fillStyle = th.accent;
      ctx.fillRect(x, by - 3, Math.max(3, q[3] * scale), bh + 6);
      x += Math.max(3, q[3] * scale);
      ctx.fillStyle = th.muted;
      ctx.globalAlpha = 0.3;
      ctx.fillRect(x, by, Math.max(0, size - ahead) * scale, bh);
      ctx.globalAlpha = 1;
    } else {
      ctx.fillStyle = th.muted;
      ctx.globalAlpha = 0.55;
      ctx.fillRect(x, by, size * scale, bh);
      ctx.globalAlpha = 1;
    }
    ctx.font = FONT;
    ctx.fillStyle = th.muted;
    let note = "no order of ours";
    if (open && !atBest) note = `our order rests inside the spread at ${px(q[2])}: first in line`;
    else if (atBest) note = `our order: ${(q[4] * lot).toFixed(3)} BTC ahead of it, ${(q[3] * lot).toFixed(3)} BTC ours`;
    else if (q[0] === 1) note = "our order is in flight";
    ctx.fillText(note, pad, by + bh + 16);
  };

  side("ASK", h * 0.17, t.ask, t.aq, t.a, th.sell);
  // spread line
  const spreadY = h * 0.5;
  ctx.strokeStyle = th.grid;
  ctx.beginPath();
  ctx.moveTo(pad, spreadY);
  ctx.lineTo(w - pad, spreadY);
  ctx.stroke();
  ctx.fillStyle = th.muted;
  ctx.font = FONT;
  ctx.textAlign = "center";
  ctx.fillText(`spread ${((t.ask - t.bid) * hello.tick_usd).toFixed(1)}  ·  mid ${px(t.mid)}`, w / 2, spreadY - 6);
  ctx.textAlign = "left";
  side("BID", h * 0.67, t.bid, t.bq, t.b, th.buy);
  ctx.font = `11px ${SANS}`;
  ctx.fillStyle = th.muted;
  ctx.fillText("Only the best level exists in the public history; queue position is an approximation.", pad, h - 8);
}

// ---- 2. price chart: bid, ask, our quotes, our fills --------------------------------------------------------------

export function drawPrice(ctx: CanvasRenderingContext2D, w: number, h: number, s: EngineStore, th: Theme) {
  const n = s.ts.length;
  const hello = s.hello;
  if (n < 2 || !hello) return waiting(ctx, w, h, th, "waiting for data");
  const L = 8, R = 62, T = 10, B = 22;
  const cw = w - L - R, ch = h - T - B;
  let lo = Infinity, hi = -Infinity;
  for (let i = 0; i < n; i++) {
    lo = Math.min(lo, s.bid[i], isNaN(s.bidQuote[i]) ? Infinity : s.bidQuote[i]);
    hi = Math.max(hi, s.ask[i], isNaN(s.askQuote[i]) ? -Infinity : s.askQuote[i]);
  }
  for (const f of s.fills) {
    lo = Math.min(lo, f.price);
    hi = Math.max(hi, f.price);
  }
  const span = Math.max(hi - lo, 6);
  lo -= span * 0.12;
  hi += span * 0.12;
  const t0 = s.ts[0], t1 = s.ts[n - 1];
  const X = (t: number) => L + ((t - t0) / Math.max(t1 - t0, 1e-9)) * cw;
  const Y = (p: number) => T + (1 - (p - lo) / (hi - lo)) * ch;

  ctx.font = MONO;
  ctx.textBaseline = "middle";
  ctx.strokeStyle = th.grid;
  ctx.fillStyle = th.muted;
  ctx.lineWidth = 1;
  for (let i = 0; i <= 4; i++) {
    const p = lo + ((hi - lo) * i) / 4;
    const y = Math.round(Y(p)) + 0.5;
    ctx.beginPath();
    ctx.moveTo(L, y);
    ctx.lineTo(L + cw, y);
    ctx.stroke();
    ctx.fillText((p * hello.tick_usd).toFixed(1), L + cw + 6, y);
  }
  ctx.textBaseline = "alphabetic";
  ctx.fillText(`event time ${(t1 - t0).toFixed(0)} s shown`, L, h - 6);

  const line = (arr: number[], color: string, width: number, dash: number[] = []) => {
    ctx.strokeStyle = color;
    ctx.lineWidth = width;
    ctx.setLineDash(dash);
    ctx.beginPath();
    for (let i = 0; i < n; i++) (i ? ctx.lineTo(X(s.ts[i]), Y(arr[i])) : ctx.moveTo(X(s.ts[0]), Y(arr[0])));
    ctx.stroke();
    ctx.setLineDash([]);
  };
  ctx.beginPath();
  for (let i = 0; i < n; i++) (i ? ctx.lineTo(X(s.ts[i]), Y(s.mid[i])) : ctx.moveTo(X(s.ts[0]), Y(s.mid[0])));
  ctx.lineTo(X(t1), T + ch);
  ctx.lineTo(X(t0), T + ch);
  ctx.closePath();
  ctx.fillStyle = areaUnder(ctx, th.accent, T, T + ch, 16);
  ctx.fill();
  line(s.ask, th.sell, 1);
  line(s.bid, th.buy, 1);
  ctx.shadowColor = th.accent;
  ctx.shadowBlur = 8;
  line(s.mid, th.ink, 1.4);
  ctx.shadowBlur = 0;

  // our resting quotes, drawn as thick segments only while they exist
  const segs = (arr: number[], color: string) => {
    ctx.strokeStyle = color;
    ctx.lineWidth = 3;
    ctx.lineCap = "round";
    let open = false;
    ctx.beginPath();
    for (let i = 0; i < n; i++) {
      if (isNaN(arr[i])) {
        open = false;
        continue;
      }
      if (!open) ctx.moveTo(X(s.ts[i]), Y(arr[i]));
      else ctx.lineTo(X(s.ts[i]), Y(arr[i]));
      open = true;
    }
    ctx.stroke();
    ctx.lineCap = "butt";
  };
  segs(s.bidQuote, th.buy);
  segs(s.askQuote, th.sell);

  // fills: triangle up = we bought, down = we sold
  for (const f of s.fills) {
    if (f.ts < t0) continue;
    const x = X(f.ts), y = Y(f.price);
    ctx.fillStyle = f.side === 0 ? th.buy : th.sell;
    ctx.strokeStyle = th.bg;
    ctx.lineWidth = 2;
    ctx.beginPath();
    if (f.side === 0) {
      ctx.moveTo(x, y - 8); ctx.lineTo(x - 6, y + 4); ctx.lineTo(x + 6, y + 4);
    } else {
      ctx.moveTo(x, y + 8); ctx.lineTo(x - 6, y - 4); ctx.lineTo(x + 6, y - 4);
    }
    ctx.closePath();
    ctx.stroke();
    ctx.fill();
  }
}

// ---- 3. signal gauge ---------------------------------------------------------------------------------------------

export function drawSignal(ctx: CanvasRenderingContext2D, w: number, h: number, s: EngineStore, th: Theme) {
  const t = s.latest;
  const hello = s.hello;
  if (!t || !hello) return waiting(ctx, w, h, th, "waiting for data");
  const tol = hello.config.tolerance;
  const range = Math.max(15, Math.ceil(Math.abs(tol) * 1.5));
  const pad = 14, gy = 34, gh = 22, gw = w - pad * 2;
  const X = (v: number) => pad + ((Math.max(-range, Math.min(range, v)) + range) / (2 * range)) * gw;

  ctx.fillStyle = th.grid;
  ctx.fillRect(pad, gy, gw, gh);
  // where the rule lets us quote (1-tick spread): bid when signal >= -tolerance, ask when signal <= tolerance
  ctx.globalAlpha = 0.22;
  ctx.fillStyle = th.buy;
  ctx.fillRect(X(-tol), gy, X(range) - X(-tol), gh);
  ctx.fillStyle = th.sell;
  ctx.fillRect(X(-range), gy, X(tol) - X(-range), gh);
  ctx.globalAlpha = 1;
  ctx.strokeStyle = th.muted;
  ctx.beginPath();
  ctx.moveTo(X(0) + 0.5, gy - 4);
  ctx.lineTo(X(0) + 0.5, gy + gh + 4);
  ctx.stroke();

  ctx.font = FONT;
  ctx.fillStyle = th.muted;
  ctx.fillText(`${-range}`, pad, gy + gh + 18);
  ctx.textAlign = "right";
  ctx.fillText(`+${range} ticks`, w - pad, gy + gh + 18);
  ctx.textAlign = "left";
  ctx.fillStyle = th.sell;
  ctx.fillText("◀ ask side allowed", pad, gy - 10);
  ctx.fillStyle = th.buy;
  ctx.textAlign = "right";
  ctx.fillText("bid side allowed ▶", w - pad, gy - 10);
  ctx.textAlign = "left";

  if (t.ready) {
    const x = X(t.sig);
    ctx.fillStyle = th.ink;
    ctx.beginPath();
    ctx.moveTo(x, gy + gh + 2);
    ctx.lineTo(x - 7, gy + gh + 13);
    ctx.lineTo(x + 7, gy + gh + 13);
    ctx.closePath();
    ctx.fill();
    ctx.font = `600 20px ${MONOF}`;
    ctx.fillText((t.sig >= 0 ? "+" : "") + t.sig.toFixed(2) + " ticks", pad, gy + gh + 46);
  } else {
    ctx.fillStyle = th.muted;
    ctx.fillText("collecting one second of history…", pad, gy + gh + 40);
  }

  // recent history as a sparkline
  const n = s.sig.length;
  if (n > 2) {
    const sy = h - 44, sh = 34;
    ctx.strokeStyle = th.grid;
    ctx.beginPath();
    ctx.moveTo(pad, sy + sh / 2 + 0.5);
    ctx.lineTo(w - pad, sy + sh / 2 + 0.5);
    ctx.stroke();
    ctx.strokeStyle = th.accent;
    ctx.lineWidth = 1.6;
    ctx.beginPath();
    for (let i = 0; i < n; i++) {
      const x = pad + (i / (n - 1)) * gw;
      const y = sy + sh / 2 - (Math.max(-range, Math.min(range, s.sig[i])) / range) * (sh / 2);
      i ? ctx.lineTo(x, y) : ctx.moveTo(x, y);
    }
    ctx.stroke();
  }
}

// ---- 4. equity and position -------------------------------------------------------------------------------------

export function drawPnl(ctx: CanvasRenderingContext2D, w: number, h: number, s: EngineStore, th: Theme) {
  const t = s.latest;
  const hello = s.hello;
  const n = s.eq.length;
  if (!t || !hello || n < 2) return waiting(ctx, w, h, th, "waiting for data");
  const L = 8, R = 62, T = 8, posH = 40;
  const cw = w - L - R, ch = h - T - posH - 18;
  let lo = Math.min(0, ...s.eq), hi = Math.max(0, ...s.eq);
  if (hi - lo < 0.05) { hi += 0.03; lo -= 0.03; }
  const pad = (hi - lo) * 0.1;
  lo -= pad; hi += pad;
  const X = (i: number) => L + (i / (n - 1)) * cw;
  const Y = (v: number) => T + (1 - (v - lo) / (hi - lo)) * ch;

  ctx.strokeStyle = th.grid;
  ctx.lineWidth = 1;
  ctx.beginPath();
  ctx.moveTo(L, Math.round(Y(0)) + 0.5);
  ctx.lineTo(L + cw, Math.round(Y(0)) + 0.5);
  ctx.stroke();
  ctx.font = MONO;
  ctx.fillStyle = th.muted;
  ctx.textBaseline = "middle";
  ctx.fillText("$0", L + cw + 6, Y(0));
  ctx.fillStyle = t.eq >= 0 ? th.buy : th.sell;
  ctx.fillText((t.eq >= 0 ? "+$" : "−$") + Math.abs(t.eq).toFixed(2), L + cw + 6, Math.max(T + 6, Math.min(T + ch - 6, Y(t.eq))));
  ctx.textBaseline = "alphabetic";

  const lineCol = t.eq >= 0 ? th.buy : th.sell;
  ctx.beginPath();
  for (let i = 0; i < n; i++) (i ? ctx.lineTo(X(i), Y(s.eq[i])) : ctx.moveTo(X(i), Y(s.eq[i])));
  ctx.lineTo(X(n - 1), Y(0));
  ctx.lineTo(X(0), Y(0));
  ctx.closePath();
  const far = t.eq >= 0 ? Math.max(...s.eq) : Math.min(...s.eq);
  const gr = ctx.createLinearGradient(0, Y(0), 0, Y(far) + (t.eq >= 0 ? -1 : 1));
  gr.addColorStop(0, alpha(lineCol, 0));
  gr.addColorStop(1, alpha(lineCol, 24));
  ctx.fillStyle = gr;
  ctx.fill();
  ctx.strokeStyle = lineCol;
  ctx.lineWidth = 2;
  ctx.lineJoin = "round";
  ctx.beginPath();
  for (let i = 0; i < n; i++) (i ? ctx.lineTo(X(i), Y(s.eq[i])) : ctx.moveTo(X(i), Y(s.eq[i])));
  ctx.stroke();
  ctx.fillStyle = lineCol;
  ctx.beginPath();
  ctx.arc(X(n - 1), Y(s.eq[n - 1]), 3.5, 0, Math.PI * 2);
  ctx.fill();

  // position bar, centred on zero, limited by the position limit
  const maxPos = hello.config.max_pos_lots;
  const by = h - posH + 4, bh = 14, bx = L, bw = cw;
  ctx.fillStyle = th.grid;
  ctx.fillRect(bx, by, bw, bh);
  const frac = Math.max(-1, Math.min(1, t.pos / maxPos));
  ctx.fillStyle = frac >= 0 ? th.buy : th.sell;
  ctx.fillRect(bx + bw / 2, by, (frac * bw) / 2, bh);
  ctx.strokeStyle = th.muted;
  ctx.beginPath();
  ctx.moveTo(bx + bw / 2 + 0.5, by - 2);
  ctx.lineTo(bx + bw / 2 + 0.5, by + bh + 2);
  ctx.stroke();
  ctx.font = FONT;
  ctx.fillStyle = th.muted;
  ctx.fillText(`position ${(t.pos * hello.lot_btc).toFixed(3)} BTC (limit ±${(maxPos * hello.lot_btc).toFixed(3)})`, bx, by + bh + 16);
}

// ---- 5. latency of the strategy step ------------------------------------------------------------------------------

export function drawLatency(ctx: CanvasRenderingContext2D, w: number, h: number, s: EngineStore, th: Theme) {
  const t = s.latest;
  if (!t || t.nlat === 0) return waiting(ctx, w, h, th, "waiting for data");
  const names = ["median", "p90", "p99", "p99.9", "worst"];
  const pad = 14, lx = 60, rx = 78;
  const bw = w - lx - rx - pad;
  const rowH = Math.min(30, (h - 34) / 5);
  const lo = 1, hi = 6; // log10(ns): 10 ns .. 1 ms
  for (let i = 0; i < 5; i++) {
    const v = Math.max(t.lat[i], 1);
    const frac = Math.max(0.02, Math.min(1, (Math.log10(v) - lo) / (hi - lo)));
    const y = 12 + i * rowH;
    ctx.font = FONT;
    ctx.fillStyle = th.muted;
    ctx.fillText(names[i], pad, y + 13);
    ctx.fillStyle = th.grid;
    ctx.fillRect(lx, y + 2, bw, 14);
    ctx.fillStyle = i === 4 ? th.warn : th.accent;
    ctx.fillRect(lx, y + 2, bw * frac, 14);
    ctx.fillStyle = th.ink;
    ctx.font = MONO;
    ctx.fillText(fmtNs(v), lx + bw + 8, y + 14);
  }
  ctx.font = `11px ${SANS}`;
  ctx.fillStyle = th.muted;
  ctx.fillText(`log scale 10 ns to 1 ms · ${t.nlat.toLocaleString("en-US")} updates timed`, pad, h - 8);
}
