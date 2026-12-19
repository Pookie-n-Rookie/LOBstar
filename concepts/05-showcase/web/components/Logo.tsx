// The LOBstar identity: a mark made of an order-book ladder (bids left, asks right, a star-like burst at the touch)
// and a wordmark with LOB in capitals and "star" in lower case.

export function Mark({ size = 28 }: { size?: number }) {
  // Seven rows; bid bars grow left from the centre line, ask bars grow right. Together they read as a depth chart / star.
  const bids = [3, 6, 9, 12, 9, 6, 3];
  const asks = [3, 6, 9, 12, 9, 6, 3].reverse();
  return (
    <svg width={size} height={size} viewBox="0 0 32 32" aria-hidden>
      <rect width="32" height="32" rx="8" fill="var(--panel-2)" stroke="var(--line-2)" />
      {bids.map((w, i) => (
        <rect key={`b${i}`} x={16 - w - 1} y={5 + i * 3.4} width={w} height={2.2} rx={1.1} fill="var(--buy)" />
      ))}
      {asks.map((w, i) => (
        <rect key={`a${i}`} x={17} y={5 + i * 3.4} width={w} height={2.2} rx={1.1} fill="var(--sell)" />
      ))}
    </svg>
  );
}

export function Wordmark({ className = "" }: { className?: string }) {
  return (
    <span className={`inline-flex items-baseline ${className}`} aria-label="LOBstar">
      <span className="font-black tracking-tight">LOB</span>
      <span className="bg-gradient-to-r from-accent to-buy bg-clip-text font-light tracking-tight text-transparent">star</span>
    </span>
  );
}

// A decorative, animated order-book ladder for the home page. Pure CSS animation, no data, no timers.
export function Ladder() {
  const rows = 9;
  const mid = 26350.0;
  const asks = Array.from({ length: rows }, (_, i) => ({ p: mid + 0.1 * (rows - i), w: [32, 58, 24, 71, 44, 90, 52, 66, 38][i] }));
  const bids = Array.from({ length: rows }, (_, i) => ({ p: mid - 0.1 * (i + 1), w: [46, 80, 34, 62, 94, 40, 72, 28, 56][i] }));
  const Row = ({ p, w, side, i }: { p: number; w: number; side: "ask" | "bid"; i: number }) => (
    <div className="relative flex h-6 items-center justify-between px-3 text-[11px]">
      <div
        className={`ladder-bar absolute inset-y-0.5 ${side === "ask" ? "right-0 rounded-l bg-sell/25" : "right-0 rounded-l bg-buy/25"}`}
        style={{ width: `${w * 0.68}%`, animationDelay: `${(i * 0.37) % 2.6}s` }}
      />
      <span className={`num mono relative ${side === "ask" ? "text-sell" : "text-buy"}`}>{p.toFixed(1)}</span>
      <span className="num mono relative text-muted">{(w * 0.37).toFixed(2)}</span>
    </div>
  );
  return (
    <div className="card overflow-hidden" aria-hidden>
      <div className="flex items-center justify-between border-b border-line px-3 py-2">
        <span className="eyebrow !text-[10px]">BTCUSDT · depth</span>
        <span className="mono text-[10px] text-muted">illustration</span>
      </div>
      {asks.map((r, i) => <Row key={`a${i}`} {...r} side="ask" i={i} />)}
      <div className="my-0.5 flex items-center justify-between border-y border-line bg-bg/40 px-3 py-1.5">
        <span className="num mono text-sm font-semibold">{mid.toFixed(1)}</span>
        <span className="mono text-[10px] text-muted">spread 0.1</span>
      </div>
      {bids.map((r, i) => <Row key={`b${i}`} {...r} side="bid" i={i + 9} />)}
    </div>
  );
}
