# 05 Showcase: Architecture

[← System overview](../../docs/ARCHITECTURE.md)

**Job:** run the whole stack locally with one command and show it clearly: a live view of the engine working, and a
dashboard of the research and strategy results. It has to look good and must not slow the engine down.

**In plain words:** the C++ engine plays a recorded trading day at high speed. It drops a small snapshot of its state
about thirty times a second into a mailbox and carries on without ever waiting. A relay passes those snapshots to the
browser, which draws them. If the browser is slow, snapshots are thrown away and counted. The engine is never held up.

Status: **built and run end to end on my machine** (Windows host, engine inside WSL2). The engine streamed frames every
33 ms with none dropped, the bridge relayed them, and the browser drew them. I checked the live view and the results
page by screenshot. I have not tried macOS or native Linux.

## 1. Two views

```mermaid
flowchart TB
    subgraph LIVE[Live view, needs the engine running]
        L1[Price<br/>bid, ask, mid, my quotes, fills]
        L2[The touch<br/>best bid and ask, my queue position]
        L3[Equity and position]
        L4[Signal<br/>predicted move, which side is allowed]
        L5[Strategy step latency<br/>median, p90, p99, p99.9, worst]
    end
    subgraph DASH[Results dashboard, works on its own]
        D1[Signal by horizon, and by day]
        D2[Expected move by book state]
        D3[Equity: signal off, permissive, strict]
        D4[Equity against the maker fee]
        D5[Markout by horizon]
        D6[Entry rule on the train days, equity per test day]
        D7[Order delay sweep, speed of the strategy step]
    end
```

The live panels show the best price level only, because the public history has no deeper book.

## 2. How data reaches the screen

```mermaid
sequenceDiagram
    participant E as Engine thread (pinned)
    participant Q as Lock-free queue
    participant T as Side thread
    participant R as Bridge (Node)
    participant B as Browser
    E->>E: replay events at the chosen speed
    E->>Q: push a snapshot every 33 ms of event time (never blocks)
    T->>Q: pop snapshots
    T->>R: one JSON line each, over local TCP
    R->>B: forward over a WebSocket
    Note over E,Q: if the queue is full the snapshot is dropped and counted,<br/>the engine does not wait
```

- **Engine side** (`tools/live_engine.cpp`): replays a slice of a day at a scaled speed. It samples in **event time**, so
  the hot path never reads a clock just to decide when to sample. A slice that starts mid-day is warm-started from the
  last best bid and ask before it, because the converted files store only changes.
- **Snapshot** (`include/lobstar/snapshot.hpp`): a small fixed-size struct and its JSON encoder. Copying it costs almost
  nothing, so the strategy's hot path is unchanged. With no observer attached, nothing extra runs.
- **Bridge** (`web/bridge/bridge.mjs`): reads the engine's JSON lines and forwards them to every connected browser. It
  remembers the engine's opening message and replays it to a browser that connects late.
- **Frontend** (`web/`): Next.js (App Router), React, TypeScript and Tailwind. Two kinds of page:
  - *Live view* (`/live`): five canvas panels. They are drawn from a `requestAnimationFrame` loop that reads a mutable
    store. **Frames never go through React state**, because dozens of updates a second would re-render the tree and
    stutter. React only lays out the panels and shows the headline numbers, refreshed four times a second.
  - *Results dashboard* (`/results`): the server reads the saved result files and the page draws SVG charts from them.
    No engine is needed, and the pages are prerendered at build time.

## 3. One command

```
python demo/run.py                       # engine on a recorded day, bridge, web app, opens the browser
python demo/run.py --results             # dashboard only
python demo/run.py --preset permissive   # a busier variant with more fills (it loses money)
```

It needs Node.js. On Windows the launcher starts the engine inside WSL. It checks that the data file, the built engine
and Node exist, and says exactly what to do if one is missing. Ctrl-C stops everything.

## 4. Design rules

- The engine never waits for the display. Dropped frames are counted and shown on the page.
- The latency panel shows the strategy step only (signal, decision, order handling, data already in memory). It says so,
  and it is not tick-to-trade.
- Colour is never the only carrier of meaning: bid and ask differ in position and label as well as colour. The page
  follows the system light or dark setting.
- Every number on screen comes from a run or a result file, not from a hard-coded example. The one exception is the
  home page's depth ladder, which is an animation and is labelled "illustration".
- One set of CSS variables in `app/globals.css` colours the page, the SVG charts and (read by name) the canvases, so
  restyling is a change in one file.

## 5. Files

```
demo/run.py                          launcher
concepts/05-showcase/
  tools/live_engine.cpp              engine process: replay, snapshots, queue, TCP side thread
  include/lobstar/snapshot.hpp       fixed-size snapshot and its JSON encoder
  tests/test_snapshot.cpp            snapshot tests
  web/bridge/bridge.mjs              TCP to WebSocket relay
  web/app/                           pages: home, live, results, global styles
  web/components/                    Nav, Logo, Panel, live view, results view, SVG charts, canvas panel
  web/lib/                           store and WebSocket client, canvas drawing, results loading
```

## 6. Testing and limits

- The snapshot encoder has 6 unit tests, including a buffer that is too small.
- The engine stream was checked with a test client (frame spacing median 33.3 ms, worst about 36 ms, none dropped) and
  with a plain WebSocket client against the bridge.
- The web app typechecks cleanly and builds. I checked the pages by screenshot, not with automated browser tests.
- Not done: interpolating between frames, a per-stage latency histogram on screen, and any display of book depth beyond
  the best level.
