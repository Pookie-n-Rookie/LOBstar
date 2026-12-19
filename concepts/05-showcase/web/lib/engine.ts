// Live data from the engine. Frames are written into a plain mutable store, NOT into React state:
// at 30 frames a second, setState would re-render the tree every time and stutter. The canvases read
// the store from a requestAnimationFrame loop; React is only told about rare changes (connection status).

export type QuoteState = [open: number, live: number, price: number, remaining: number, ahead: number];

export type Tick = {
  t: "tick" | "end" | "start";
  seq: number;
  ts: number; // event time since the start of the slice, ns
  wall: number; // wall time since the run started, ns
  qu: number;
  tr: number;
  nf: number;
  drop: number;
  valid: number;
  bid: number; // ticks
  ask: number;
  bq: number; // lots
  aq: number;
  mid: number;
  sig: number; // predicted move, ticks
  ready: number;
  kill: number;
  pos: number; // lots
  eq: number;
  sp: number;
  inv: number;
  fee: number;
  b: QuoteState;
  a: QuoteState;
  lat: [number, number, number, number, number]; // ns: p50, p90, p99, p99.9, max
  nlat: number;
  fills: [ts: number, side: number, price: number, qty: number][];
};

export type Hello = {
  t: "hello";
  file: string;
  cpu: string;
  tick_usd: number;
  lot_btc: number;
  speed: number;
  slice_s: number;
  start_s: number;
  signal_horizon_s: number;
  config: {
    beta: number;
    tolerance: number;
    half_spread: number;
    skew: number;
    qty_lots: number;
    max_pos_lots: number;
    latency_ms: number;
    fee_bps: number;
    model: string;
  };
};

export type Status = "no-bridge" | "no-engine" | "running" | "finished";

export type FillMark = { ts: number; side: number; price: number; qty: number };

const HISTORY = 1500; // frames kept (about 50 s of wall time)

export class EngineStore {
  hello: Hello | null = null;
  latest: Tick | null = null;
  end: Tick | null = null;
  status: Status = "no-bridge";
  // history, one entry per frame
  ts: number[] = [];
  bid: number[] = [];
  ask: number[] = [];
  mid: number[] = [];
  sig: number[] = [];
  eq: number[] = [];
  bidQuote: number[] = []; // our bid price in ticks, NaN if none
  askQuote: number[] = [];
  fills: FillMark[] = [];
  frames = 0;
  lastFrameAt = 0;
  onStatus: (s: Status) => void = () => {};

  private setStatus(s: Status) {
    if (s !== this.status) {
      this.status = s;
      this.onStatus(s);
    }
  }

  private reset() {
    this.latest = null;
    this.end = null;
    for (const a of [this.ts, this.bid, this.ask, this.mid, this.sig, this.eq, this.bidQuote, this.askQuote]) a.length = 0;
    this.fills.length = 0;
    this.frames = 0;
  }

  bridgeDown() {
    this.setStatus("no-bridge");
  }

  ingest(text: string) {
    let m: { t: string };
    try {
      m = JSON.parse(text);
    } catch {
      return;
    }
    switch (m.t) {
      case "bridge":
        this.setStatus((m as unknown as { engine: boolean }).engine ? (this.latest ? "running" : "running") : "no-engine");
        break;
      case "hello":
        this.hello = m as Hello;
        break;
      case "start":
        this.reset();
        this.setStatus("running");
        break;
      case "end":
        this.end = m as Tick;
        this.setStatus("finished");
        break;
      case "tick":
        this.push(m as Tick);
        if (this.status !== "running") this.setStatus("running");
        break;
    }
  }

  private push(t: Tick) {
    this.latest = t;
    this.frames++;
    this.lastFrameAt = performance.now();
    this.ts.push(t.ts / 1e9);
    this.bid.push(t.bid);
    this.ask.push(t.ask);
    this.mid.push(t.mid);
    this.sig.push(t.sig);
    this.eq.push(t.eq);
    this.bidQuote.push(t.b[0] && t.b[1] ? t.b[2] : NaN);
    this.askQuote.push(t.a[0] && t.a[1] ? t.a[2] : NaN);
    for (const f of t.fills) this.fills.push({ ts: f[0] / 1e9, side: f[1], price: f[2], qty: f[3] });
    if (this.ts.length > HISTORY) {
      const cut = this.ts.length - HISTORY;
      for (const a of [this.ts, this.bid, this.ask, this.mid, this.sig, this.eq, this.bidQuote, this.askQuote]) a.splice(0, cut);
      const t0 = this.ts[0];
      while (this.fills.length && this.fills[0].ts < t0) this.fills.shift();
    }
  }
}

export function connect(store: EngineStore, url: string): () => void {
  let ws: WebSocket | null = null;
  let timer: ReturnType<typeof setTimeout> | null = null;
  let closed = false;
  const open = () => {
    ws = new WebSocket(url);
    ws.onmessage = (e) => store.ingest(String(e.data));
    ws.onclose = () => {
      store.bridgeDown();
      if (!closed) timer = setTimeout(open, 1000);
    };
    ws.onerror = () => ws?.close();
  };
  open();
  return () => {
    closed = true;
    if (timer) clearTimeout(timer);
    ws?.close();
  };
}
