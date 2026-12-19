"use client";
import { useEffect, useMemo, useState } from "react";
import { connect, EngineStore, type Status } from "@/lib/engine";
import { drawBook, drawLatency, drawPnl, drawPrice, drawSignal } from "@/lib/draw";
import { CanvasPanel } from "./canvas/CanvasPanel";
import { Panel, Stat } from "./Panel";

const WS_URL = process.env.NEXT_PUBLIC_BRIDGE_URL ?? "ws://127.0.0.1:9301";

const STATUS_TEXT: Record<Status, string> = {
  "no-bridge": "Bridge not running. Start it with: npm run bridge (or use demo/run.py)",
  "no-engine": "Bridge is up, waiting for the engine to start",
  running: "Live",
  finished: "Run finished",
};

type Stats = {
  events: string;
  drops: number;
  fills: number;
  pos: string;
  eq: number;
  sp: number;
  inv: number;
  fee: number;
};

export default function LiveView() {
  const store = useMemo(() => new EngineStore(), []);
  const [status, setStatus] = useState<Status>("no-bridge");
  const [stats, setStats] = useState<Stats | null>(null);
  const [, bump] = useState(0);

  useEffect(() => {
    store.onStatus = (s) => {
      setStatus(s);
      bump((n) => n + 1);
    };
    const close = connect(store, WS_URL);
    // Text numbers refresh four times a second; the canvases run on their own loop.
    const id = setInterval(() => {
      const t = store.latest;
      const h = store.hello;
      if (!t || !h) return;
      const wall = Math.max(t.wall / 1e9, 1e-9);
      setStats({
        events: Math.round((t.qu + t.tr) / wall).toLocaleString("en-US") + " /s",
        drops: t.drop,
        fills: t.nf,
        pos: (t.pos * h.lot_btc).toFixed(3) + " BTC",
        eq: t.eq,
        sp: t.sp,
        inv: t.inv,
        fee: t.fee,
      });
    }, 250);
    return () => {
      clearInterval(id);
      close();
    };
  }, [store]);

  const hello = store.hello;
  const usd = (v: number) => (v >= 0 ? "+$" : "−$") + Math.abs(v).toFixed(2);

  return (
    <div className="mx-auto flex h-[calc(100vh-56px)] max-w-[1500px] flex-col gap-3 p-3">
      <div className="card flex flex-wrap items-center gap-x-10 gap-y-2.5 px-5 py-3">
        <div className="min-w-[260px] max-w-[520px]">
          <div className="flex items-center gap-2.5">
            <span
              className={`inline-block h-2.5 w-2.5 rounded-full ${status === "running" ? "live-dot bg-buy" : status === "finished" ? "bg-accent" : "bg-muted"}`}
              aria-hidden
            />
            <span className="text-sm font-semibold">{STATUS_TEXT[status]}</span>
          </div>
        </div>
        <Stat big label="Equity" value={stats ? usd(stats.eq) : "–"} tone={stats ? (stats.eq >= 0 ? "buy" : "sell") : undefined} />
        <div className="ml-auto grid grid-cols-3 gap-x-9 gap-y-1 sm:grid-cols-6">
          <Stat label="Spread" value={stats ? usd(stats.sp) : "–"} />
          <Stat label="Inventory" value={stats ? usd(stats.inv) : "–"} />
          <Stat label="Fees" value={stats ? usd(-stats.fee) : "–"} />
          <Stat label="Position" value={stats?.pos ?? "–"} />
          <Stat label="Fills" value={stats ? String(stats.fills) : "–"} />
          <Stat label="Events" value={stats?.events ?? "–"} />
        </div>
          {hello ? (

            <div className="flex w-full flex-wrap gap-1.5">
              {[
                hello.file,
                `replay ×${hello.speed}`,
                `β ${hello.config.beta}`,
                `entry tolerance ${hello.config.tolerance} ticks`,
                `${hello.config.fee_bps} bp fee`,
                `${hello.config.latency_ms} ms latency`,
              ].map((c) => (
                <span key={c} className="mono rounded-md border border-line bg-bg/40 px-2 py-0.5 text-[11px] text-muted">
                  {c}
                </span>
              ))}
            </div>
          ) : null}
      </div>

      <div className="grid min-h-0 flex-1 grid-cols-12 grid-rows-[1fr_1fr] gap-3">
        <Panel title="Price" note="bid, ask, mid · our quotes (thick) · ▲ bought ▼ sold" className="col-span-8 row-span-1">
          <CanvasPanel store={store} draw={drawPrice} label="Price chart with our quotes and fills" />
        </Panel>
        <Panel title="The touch" note="best bid and ask, our queue position" className="col-span-4 row-span-1">
          <CanvasPanel store={store} draw={drawBook} label="Best bid and ask with our queue position" />
        </Panel>
        <Panel title="Equity" note="since the run started" className="col-span-4 row-span-1">
          <CanvasPanel store={store} draw={drawPnl} label="Equity curve and position" />
        </Panel>
        <Panel title="Signal" note="predicted move over the next second" className="col-span-4 row-span-1">
          <CanvasPanel store={store} draw={drawSignal} label="Signal gauge" />
        </Panel>
        <Panel title="Strategy step latency" note="signal + decision + orders, measured per update" className="col-span-4 row-span-1">
          <CanvasPanel store={store} draw={drawLatency} label="Latency of the strategy step" />
        </Panel>
      </div>
      <p className="px-1 text-[11px] leading-relaxed text-muted">
        Replayed recorded Binance USD-M BTCUSDT data through the C++ engine; paper trading only. The display never slows the engine: if it falls behind,
        frames are dropped and counted (so far: {stats?.drops ?? 0}). Latency is the strategy step alone, data already in memory, not a full tick-to-trade.
      </p>
    </div>
  );
}
