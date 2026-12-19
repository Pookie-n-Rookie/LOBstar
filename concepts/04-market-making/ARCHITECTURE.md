# 04 Market Making: Architecture

[← System overview](../../docs/ARCHITECTURE.md)

**Job:** quote both sides of the book around a fair value, manage inventory and risk,
and score the result honestly against a queue-aware simulated exchange.

**In plain words:** a pretend market maker keeps a buy and a sell price in the book and tries to earn the gap, against a pretend exchange that models where its orders sit in the queue. The signal from step 3 helps it avoid bad trades. The honest result is that fees remove the small profit.

Status: **implemented and measured.** Results and their limits are in `findings/FINDINGS.md`
(short version: a measured negative result; fees decide everything).

## 1. Components

```mermaid
flowchart TB
    FILE[(Event file<br/>quotes + trades)] --> REP[Replay engine<br/>concept 02]
    REP --> BOOK[Order book<br/>concept 01]
    REP -->|hook: complete quote update or trade| BT[Backtest runner<br/>backtest.cpp]
    BT --> SIM[Exchange simulator<br/>exchange_sim.hpp]
    BT --> SIG[Signal engine<br/>signal.cpp]
    SJ[signal.json<br/>concept 03] --> SIG
    SIG -->|predicted move, ticks| STR[Strategy<br/>strategy.hpp]
    RSK[Risk manager<br/>risk.hpp] --> STR
    STR -->|submit / cancel| SIM
    SIM -->|fills| PNL[PnL + markouts<br/>pnl.hpp]
    PNL --> RSK
    PNL --> OUT[(JSON result)]
```

The runner is a hook on the replay engine, called outside the timed region. The matching engine from concept 01
is not on the strategy's path; it supplies the best bid and ask, and the strategy sees only complete quote updates.

## 2. Event rules

- Every event file row marks the **last** event of a quote update with a non-zero `id`.
  The runner acts only on those and on `Trade` events, so a half-applied update is never visible.
- At equal timestamps, trades are ordered before quote updates (the converter enforces it, tested).
- Pending orders and cancels due *strictly before* an event are delivered first, those due exactly at the
  event time after it. An order arriving at the same instant as a trade therefore does not catch it.

## 3. Quoting (`strategy.hpp`)

Everything in ticks.

```
fair        = mid + beta * signal
reservation = fair - skew * (position / max_position)
want bid    = floor(reservation - half_spread)      want ask = ceil(reservation + half_spread)
bid price   = clamp(want bid, best bid, best ask - 1)
ask price   = clamp(want ask, best bid + 1, best ask)
```

- We quote at the touch or better, never behind it: depth behind the best price is unknown.
- **Pull rule.** No bid if `want bid < best bid - tolerance`, no ask if `want ask > best ask + tolerance`.
  A positive tolerance means "join unless the model says no". A **negative tolerance** means "join only if the
  model expects at least that many ticks in our favour". The chosen setting is -10.
- Risk (`risk.hpp`): position limit (the side that adds exposure is switched off), loss kill switch that latches,
  and a stale-data guard that pulls everything after 2 s without a quote update.
- A quote is replaced only when its price changes and new quotes are throttled to one per 100 ms per side.
  Pulling is never throttled.
- `decide_quotes()` is a pure function; the order manager (class `Strategy`) keeps one order per side in line with it.

## 4. Exchange simulator (`exchange_sim.hpp`)

Top of book only, post-only passive orders, one latency parameter for orders and cancels.

| Situation | Rule |
|---|---|
| Arrive at the best price | queue ahead = displayed size |
| Arrive one tick better | queue ahead = 0 |
| Arrive worse than the best | "behind": queue unknown, fills only on a trade through our price; if the best price returns to our level, queue ahead = displayed size |
| Would cross on arrival | rejected (post-only), counted |
| Trade at our price | reduces queue ahead; only the excess fills us |
| Trade through our price | fills us fully |
| Best price on the other side moves to or through us | fills us fully, at our price |
| Displayed size drops, conservative model | queue ahead = min(queue ahead, displayed). Cancels ahead of us never help beyond that |
| Displayed size drops, proportional model | the unexplained part of the drop (drop minus trades) removes the same share of the queue ahead |

Fills are tagged by cause (trade at price, trade through, quote through) so the dependence on each assumption can be
read off the output.

Assumptions that always apply: our orders never move the market; fills are at our own price; queue position
is an approximation because the public history has no deeper book.

## 5. Signal engine (`signal.cpp`)

Streams the same features the Python study used (order-flow imbalance, imbalance, signed trade flow, past
return, over 100 ms and 1 s windows), with `(t - w, t]` windows, and reads the coefficients from `signal.json`
with a small hand-written parser. Window sums, the lagged mid and the formula are checked against hand-worked
values in `tests/test_signal.cpp`; the real `signal.json` is also parsed in a test.

## 6. Scoring (`pnl.hpp`)

```
equity       = spread captured + inventory PnL - fees          (exact identity with cash + position * mid - fees)
spread term  = side * (mid just before the fill - fill price) * lots
inventory    = position * change in mid
markout(h)   = side * (mid in force at fill time + h - fill price)     per fill and per lot
```

Markouts out to 30 minutes serve as an accounting cross-check: summed over fills, long-horizon markouts must
approach equity, and for the losing variants they do.

## 7. Event loop

```mermaid
sequenceDiagram
    participant R as Replay
    participant H as Hook
    participant X as Simulator
    participant S as Strategy
    R->>H: Trade event
    H->>X: deliver due orders (strictly before), on_trade, deliver (inclusive)
    X-->>H: fills
    R->>H: complete quote update
    H->>X: deliver, on_quote (market may move through us)
    X-->>H: fills
    H->>S: update PnL, signal, then decide
    S->>X: submit / cancel (arrive after latency)
```

## 8. Files

```
include/lobstar/exchange_sim.hpp  queue model, latency, fill causes
include/lobstar/pnl.hpp           PnL split, drawdown, liquidation cost, markouts
include/lobstar/signal.hpp        signal model, streaming features, JSON parser
include/lobstar/strategy.hpp      decide_quotes + order management
include/lobstar/risk.hpp          position limit, kill switch, stale data
include/lobstar/backtest.hpp      DayResult, run_events, run_day
src/signal.cpp, src/backtest.cpp
tools/mm_backtest.cpp             CLI: one configuration over one or more days -> JSON
tools/run_sweeps.py               the experiments (tune, headline, signal, markouts, latency, fee, model)
tools/plot_findings.py            the two findings charts
tests/                            simulator, pnl and markout, strategy and risk, signal, end-to-end, converter
findings/                         experiments.json, FINDINGS.md, charts
```

## 9. Testing

- 78 test functions with hand-computed expectations across `test_simulator` (25), `test_pnl` (14),
  `test_strategy` (21), `test_signal` (10) and `test_backtest` (8), plus the converter's 6 Python tests. The end-to-end test builds a tiny stream and checks fills, PnL, markout,
  latency ordering, the kill switch, the stale guard and determinism.
- **Mutation check:** 35 deliberate bugs (sign flips, off-by-one comparisons, removed clamps, wrong ordering of
  delivery) were applied one at a time to a copy of the code; the tests caught all 35. Three escaped at first and
  each led to a new test.
- Also run under ASan + UBSan, Clang, and clang-tidy (bugprone and performance): clean.

## 10. Optional extra, not built

A triangular-arbitrage check across three books: opportunity if
`rate1 * rate2 * rate3 * (1 - fee)^3 > 1`. It would reuse the same engine as a separate small module.
