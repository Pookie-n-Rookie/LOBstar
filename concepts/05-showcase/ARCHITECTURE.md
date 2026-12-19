# 05 Showcase: Architecture

**Job:** run the whole stack locally with one command and show it clearly: a live view
of the engine working, and a dashboard of the research and strategy results. It must be
good to look at and must not slow the engine down.

Status: **built and run end to end on the author's machine** (Windows host, engine inside WSL2): the engine streams
frames every 33 ms with none dropped, the bridge relays them, and the browser draws them. The live view and the
results page were checked by screenshot after the design pass. Not tested on macOS or native Linux.

## 1. Two views

```mermaid
flowchart TB
    subgraph LIVE[Live view]
        L1[Order book ladder<br/>depth bars, best bid and ask]
        L2[Price chart<br/>mid, microprice, our quotes, fills]
        L3[Signal gauge<br/>predicted move in ticks]
        L4[Inventory and PnL curve]
        L5[Latency panel<br/>per-stage histogram with p50, p99, p99.9]
    end
    subgraph DASH[Results dashboard]
        D1[Signal decay by horizon<br/>with per-day spread]
        D2[Imbalance profile<br/>expected move by book state]
        D3[Latency sweep<br/>PnL against order delay]
        D4[PnL split<br/>spread, inventory, fees]
        D5[Markout by horizon]
    end
```

## 2. How data reaches the screen

```mermaid
sequenceDiagram
    participant E as Engine thread (pinned)
    participant Q as SPSC queue
    participant T as Side thread
    participant B as Browser
    E->>E: process events at replay speed
    E->>Q: push state snapshot every ~33 ms (never blocks)
    T->>Q: pop snapshots
    T->>B: encode frame, send on local WebSocket
    Note over E,Q: if the queue is full the snapshot is dropped,<br/>the engine does not wait
```

- **Engine side:** a snapshot is a small fixed-size struct (top levels, mid, microprice,
  signal, quotes, position, PnL, latency histogram counters). Writing it costs a copy, so
  the hot path is unchanged. The lock-free queue is the one built in concept 02.
- **Transport:** a WebSocket on localhost, one JSON or binary frame per snapshot. Frames
  are for display only; nothing is read back by the engine.
- **Frontend:** a Next.js app (App Router, React, TypeScript, Tailwind) that lives in this
  repository at `concepts/05-showcase/web/`, separate from any other site. It has two kinds of page:
  - *Live view* (local only): the book ladder, price chart and latency histogram are drawn on
    `<canvas>` from a `requestAnimationFrame` loop that reads the latest frame from a ref.
    **Frames never go through React state**, because dozens of updates a second would
    re-render the tree and stutter. React only lays out the panels, controls and labels.
    Rendering interpolates between frames so the display stays smooth at a lower rate.
  - *Results dashboard*: server-rendered pages that read the JSON files that concepts 03 and 04
    write (`results.json`, and later the strategy results). It needs no engine running and can
    be built as a static export.
- **Bridge:** a small separate process (not part of Next.js) that reads frames from the engine
  and serves them on a localhost WebSocket.

## 3. One command

```
python demo/run.py            # starts the engine on a recorded day, the bridge and the web app, opens the browser
python demo/run.py --results  # dashboard only
```

Needs Node.js (LTS) for the web app. The launcher checks that the data, the built binaries and
Node exist, and says exactly what to do if not.

## 4. Design rules

- The engine never waits for the display. Dropped frames are counted and shown.
- The latency panel shows the engine's own measured numbers, labelled with the CPU and
  mode, and says clearly when it is running a scaled replay (timing is still measured per
  event, not per frame).
- Colour is never the only carrier of meaning (bid and ask differ in position and label as
  well as colour), and the page works in light and dark.
- Every number on screen comes from a run, not from a hard-coded example.

## 5. Planned files

```
demo/run.py                 launcher
concepts/05-showcase/web/bridge/   WebSocket bridge process
concepts/05-showcase/web/   Next.js app
  app/live/                 live view (local only)
  app/results/              results dashboard (static-exportable)
  components/canvas/        book ladder, price chart, latency histogram (canvas, ref-driven)
  lib/                      frame decoding, loading the findings JSON
include/lobstar/snapshot.hpp   fixed-size snapshot struct (engine side)
```

## 6. As built

- `tools/live_engine.cpp`: replays a slice of a day at a chosen speed (scaled clock), samples a `Snapshot` every
  33 ms of wall time using EVENT time (no clock read on the hot path), pushes it through the SPSC queue (dropped and
  counted if full), and a side thread formats JSON lines onto a TCP socket bound to 127.0.0.1. A slice that starts
  mid-day is warm-started from the latest best bid and ask before it.
- `include/lobstar/snapshot.hpp` + `tests/test_snapshot.cpp`: the fixed-size struct and its JSON encoder.
- The strategy runner got an optional observer callback; with none set, nothing extra runs.
- `web/bridge/bridge.mjs`: TCP to WebSocket relay, replays the engine's opening message to late browsers.
- `web/`: `/live` (five canvas panels fed from a mutable store through requestAnimationFrame, never React state) and
  `/results` (server-rendered SVG charts from `results.json` and `experiments.json`).
- `demo/run.py`: starts engine (through WSL on Windows), bridge and web app, stops them on Ctrl-C.
- The live panels show the best level only: the public history has no deeper book.
- Design: one set of CSS variables in `app/globals.css` colours the page, the SVG charts and the canvases (`lib/draw.ts`
  reads them by name), so a restyle is one file. Dark by default, light through `prefers-color-scheme`. Chart colours
  are those variables, never fixed hex values. The home page's headline numbers are read from the result files like the
  charts, not typed in.
- `components/Nav.tsx` is the only client component outside the live view; every results chart is server-rendered SVG.
