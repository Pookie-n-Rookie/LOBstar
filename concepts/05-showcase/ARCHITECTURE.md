# 05 Showcase: Architecture

**Job:** run the whole stack locally with one command and show it clearly: a live view
of the engine working, and a dashboard of the research and strategy results. It must be
good to look at and must not slow the engine down.

Status: planned. Nothing here is implemented yet. It is built after concept 04, because it
displays what 03 and 04 produce.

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
  the hot path is unchanged. The lock-free queue is the one planned in concept 02.
- **Transport:** a WebSocket on localhost, one JSON or binary frame per snapshot. Frames
  are for display only; nothing is read back by the engine.
- **Browser:** plain JavaScript modules and Canvas, no build step, no external services,
  works offline. Rendering is driven by `requestAnimationFrame` and interpolates between
  frames, so the display stays smooth at a lower update rate.
- **Results dashboard:** reads the JSON files that concepts 03 and 04 write
  (`results.json`, and later the strategy results). It needs no engine running.

## 3. One command

```
python demo/run.py            # starts the engine on a recorded day, the bridge, and opens the browser
python demo/run.py --results  # dashboard only
```

The launcher checks that the data and the built binaries exist and says exactly what to
do if not.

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
demo/bridge/                WebSocket side thread or process
demo/web/index.html         live view
demo/web/dashboard.html     results dashboard
demo/web/js/*.js            book ladder, charts, histogram, signal gauge
include/lobstar/snapshot.hpp   fixed-size snapshot struct (engine side)
```
