# 04 Market Making: Architecture

**Job:** quote both sides of the book around a fair value, manage inventory and risk,
and score the result honestly against a simulated exchange.

Status: planned. Nothing here is implemented yet.

## 1. Components

```mermaid
flowchart TB
    BOOK[Order book<br/>from concept 01] --> FV[Fair value<br/>microprice + signal drift]
    SIG[Signal config<br/>from concept 03] --> FV
    FV --> QUO[Quote calculator<br/>half-spread + inventory skew]
    INV[Inventory tracker] --> QUO
    QUO --> RSK[Risk manager<br/>position limit, loss limit,<br/>stale-data guard]
    RSK --> OM[Order manager<br/>live quotes, replace or cancel]
    OM --> SIM[Exchange simulator]
    SIM -->|fills| INV
    SIM -->|fills, fees| PNL[PnL accounting]
    BOOK --> PNL
    PNL --> OUT[(Results)]
```

## 2. Quoting

```
reservation = fair_value - skew * inventory
bid         = reservation - half_spread
ask         = reservation + half_spread
```

- `skew` leans quotes against the current position, so inventory drifts back to zero.
- The Avellaneda-Stoikov model gives principled values for `skew` and `half_spread`
  from volatility, risk aversion, and fill intensity. Version one may start with fixed
  tuned values and add the model afterwards, stated plainly either way.
- When the signal predicts an adverse move, the quote on the exposed side is pulled or
  widened.
- Quotes snap to the tick grid and are skipped if they would cross the book.

## 2b. Inputs from earlier concepts

- **Signal:** `concepts/03-signal-research/findings/signal.json`: a linear formula giving the
  expected mid-price change in ticks over the next second, from book imbalance and flow
  features. Out-of-sample IC about 0.38, typical size 2.5 ticks. Too small to cross a spread for,
  so it is used to lean and pull quotes, not to trade on its own.
- **Market data:** Binance futures `bookTicker` (best bid and ask changes) and `aggTrades`,
  converted to event files. These have only the best level, so queue position is modelled at the
  top of the book (volume ahead when we join, reduced by trades at that price) and is an
  approximation; the simulator says so in its output.
- **Fees** are parameters, swept over a range that includes zero and a rebate, because the
  edge per fill is a few ticks.

## 3. Exchange simulator

```mermaid
flowchart LR
    ORD[Order from strategy] --> LAT[Latency delay<br/>configurable]
    LAT --> Q[Join queue at price<br/>record volume ahead]
    TR[Trades from the data] --> DEC[Reduce volume ahead]
    Q --> DEC
    DEC --> F{Volume ahead<br/>fully traded?}
    F -- yes --> FILL[Fill, apply fee]
    F -- no --> WAIT[Keep waiting]
    CAN[Cancel from strategy] --> LAT2[Latency delay] --> RM[Remove if not yet filled]
```

Conservative assumptions, all stated in the README:
- A fill needs real traded volume past our queue position.
- Cancels placed ahead of us in the queue are assumed not to help us.
- Our orders do not move the market in the replay.
- Fees and latency are always applied.

## 4. Event loop

```mermaid
sequenceDiagram
    participant R as Replay
    participant B as Book
    participant S as Strategy
    participant X as Simulator
    R->>B: market event
    B->>S: book changed
    S->>S: fair value, quotes, risk check
    S->>X: place or cancel (arrives after latency)
    R->>X: trade event
    X->>S: fill
    S->>S: update inventory
```

## 5. Evaluation

```
PnL           = spread captured + inventory PnL - fees
markout(h)    = side * (mid(fill time + h) - fill price)   averaged over fills
fill rate     = filled quotes / quotes placed
max drawdown  = largest peak-to-trough fall in cumulative PnL
```

- **Markout** shows adverse selection: persistently negative values mean fills happen
  just before the price moves against us.
- **Latency sweep:** the same run repeated with different order delays, showing how
  much speed matters for this strategy.
- **Out of sample:** parameters are set on earlier data and the headline numbers come
  from later data.
- Results are reported with the limits of the simulation, not as proof of real profit.

## 6. Optional extra, only if time allows

A triangular-arbitrage check across three books: opportunity if
`rate1 * rate2 * rate3 * (1 - fee)^3 > 1`. It reuses the same engine and is a separate
small module.

## 7. Planned files

```
include/lobstar/strategy.hpp       fair value, quotes
include/lobstar/risk.hpp
include/lobstar/order_manager.hpp
include/lobstar/simulator.hpp      queue model, latency, fees
include/lobstar/pnl.hpp            PnL split, markout
src/*.cpp
tests/test_quotes.cpp              skew and tick-snapping cases
tests/test_simulator.cpp           queue and fill cases with hand-computed answers
tests/test_pnl.cpp
```
