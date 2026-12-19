# Concept 05: Showing a fast engine on a screen, from zero to the details

## 1. The plain-language version

The C++ engine is a race car. A browser is a slow, polite spectator. If the car waits for the spectator to
finish clapping before it turns the next corner, it stops being a race car.

So the rule of this concept is: **the engine never waits for the display.** It does its work, drops a small
snapshot of "what is happening right now" into a mailbox, and moves on. Something else picks the snapshots up and
shows them. If the display is too slow, snapshots are thrown away and counted. The engine is never slowed down.

## 2. The words

| Word | Meaning |
|---|---|
| Snapshot | A small fixed-size record of the engine's state at one moment (prices, our orders, equity, signal) |
| Frame | One snapshot as the browser receives and draws it |
| Bridge | A tiny program that turns the engine's plain network stream into something a browser can read |
| WebSocket | A browser connection that stays open so the server can push data without being asked each time |
| Canvas | A browser drawing surface you paint pixel by pixel from code |
| SVG | Drawings described as shapes (lines, rectangles), good for charts that do not change every frame |
| Server-rendered | Built on the server before the page arrives, so the page needs no extra work to show |
| Warm start | Starting a replay in the middle of a day with the book already filled in |

## 3. The pipeline

```
live_engine (C++, in WSL)  ->  TCP on localhost  ->  bridge (Node)  ->  WebSocket  ->  browser (Next.js)
 hot loop, never blocks         JSON lines              relay only                       canvases + stats
```

1. The engine replays a recorded day at a chosen speed (for example 20 times real time).
2. Every 33 ms **of event time** it fills in a snapshot and pushes it into a lock-free queue (the one built in
   concept 02). Using event time means the hot path never reads a clock just to decide when to sample.
3. A side thread takes snapshots out of the queue, turns them into one line of JSON each and writes them to a
   local TCP port.
4. The bridge reads those lines and forwards them to every connected browser.
5. The browser stores the frames in a plain array and a `requestAnimationFrame` loop paints them.

## 4. Why each choice

**Drop, don't block.** The queue between the engine and the side thread has 256 slots. If it is full, the new
snapshot is discarded and a counter goes up. The page shows that counter. A dropped frame costs a smoother
picture; a blocked engine would cost the one thing this project exists to measure.

**Why not React state for the live data.** React redraws components when state changes. At 30 frames a second with
hundreds of points that would mean 30 renders a second per chart, and the garbage that creates would cause visible
stutter. So live data lives in a mutable store outside React, the canvases read it directly, and React is told only
about rare things, like "connected" or "finished". The text numbers refresh four times a second on a timer.

**Canvas for live, SVG for results.** Canvas is fast for things that change every frame. The results page shows
saved numbers that never change, so server-rendered SVG is simpler, sharper, and works without any engine running.

**Warm start.** The converted data files contain only *changes* to the best price, not periodic full copies. If a
slice starts at 14:00, the book is empty until each side changes for the first time. A pre-pass finds the last bid
and ask before 14:00 and inserts them as two synthetic events at the start.

**One set of colours.** The CSS variables in `app/globals.css` colour the page, the SVG charts and (read by name
from JavaScript) the canvases, so the whole look changes in one place.

## 5. What the screen shows, and what it does not

- **Price**: bid, ask and mid, my resting quotes as thick segments, and a marker at each fill.
- **The touch**: the best bid and ask with their sizes, and where my order sits in the queue. The data has only the
  best level, so the queue position is an approximation.
- **Equity and position**: running profit and the inventory against its limit.
- **Signal**: the model's predicted move over the next second, and which side the rule currently allows.
- **Strategy step latency**: the time my code takes per update (median, p90, p99, p99.9, worst). It excludes parsing
  and the network, so it is **not** tick-to-trade.

## 6. Advanced details

- **Single-producer single-consumer.** There is exactly one thread writing the queue (the engine) and one reading it
  (the side thread). That restriction is what makes the queue lock-free and cheap.
- **Frame pacing.** Frames arrive about every 33 ms of wall time at the chosen speed; in testing the gap had a
  median of 33.3 ms and a worst case near 36 ms, with none dropped.
- **Windows to WSL.** The engine runs inside WSL2 and listens on `127.0.0.1`. Windows forwards localhost to WSL, so
  the Node bridge on the Windows side can connect to it without extra setup.
- **Late joiners.** The bridge remembers the engine's opening message (symbol, tick size, settings) and replays it
  to a browser that connects later, so a refresh does not lose the context.
- **Honesty built in.** The page labels what the latency means, states paper trading only, and counts dropped
  frames instead of hiding them.

## 7. Quiz

1. Why does the engine drop frames instead of waiting when the queue is full?
2. Why is live data kept out of React state?
3. Why sample in event time rather than reading the clock?
4. What would be wrong with calling the strategy latency "tick-to-trade"?
5. Why does a slice that starts mid-day need a warm start?

Answers: (1) a blocked engine would distort the thing being measured; (2) re-rendering at 30 frames a second causes
churn and stutter; (3) a clock read on the hot path costs time and adds noise; (4) it excludes network, parsing and
the exchange, which dominate real tick-to-trade; (5) the files hold only changes, so the book is empty until each
side first changes.

## 8. Code map

| File | Role |
|---|---|
| `tools/live_engine.cpp` | The engine process: replay, snapshots, queue, TCP side thread |
| `include/lobstar/snapshot.hpp` | The fixed-size snapshot and its JSON encoder |
| `web/bridge/bridge.mjs` | TCP to WebSocket relay |
| `web/lib/engine.ts` | The mutable store and the WebSocket client |
| `web/lib/draw.ts` | Canvas drawing for the five live panels |
| `web/components/charts.tsx` | SVG charts with hover tooltips for the results page |
| `demo/run.py` | One-command launcher |
