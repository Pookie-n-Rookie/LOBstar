# LOBSTAR Architecture: System Overview

Status: concepts 01 (order book), 02 (replay and latency) and 03 (signal research) are
implemented. The lock-free queue in 02, concept 04 (market making) and concept 05 (local
demo and visualizer) are planned. Each concept's own document says exactly what is built.
Diagrams are Mermaid and render on GitHub and in VS Code.

Each concept has its own detailed architecture next to its code:

| Folder | Detailed architecture |
|---|---|
| `concepts/00-toolchain` | [build and flags smoke test](../concepts/00-toolchain/ARCHITECTURE.md) |
| `concepts/01-order-book` | [order book, pool, matching, reference book](../concepts/01-order-book/ARCHITECTURE.md) |
| `concepts/02-replay-latency` | [event files, replay, timing, histograms, level-2 adapter; queue still planned](../concepts/02-replay-latency/ARCHITECTURE.md) |
| `concepts/03-signal-research` | [signal research on real data (Python), checked against the C++ features](../concepts/03-signal-research/ARCHITECTURE.md) |
| `concepts/04-market-making` | [strategy, risk, exchange simulator, PnL](../concepts/04-market-making/ARCHITECTURE.md) |
| `concepts/05-showcase` | [local demo: live engine view and results dashboard](../concepts/05-showcase/ARCHITECTURE.md) |

## 1. Hot path: from market data to orders

One deterministic pipeline. Every stage is timestamped with the CPU cycle counter,
so latency can be reported per stage.

```mermaid
flowchart LR
    subgraph SRC[Market data]
        REC[(Recorded files<br/>public feed)]
        GEN[Synthetic generator]
    end

    REC --> REP
    GEN --> REP

    subgraph ENG[C++ engine]
        REP[Replay<br/>deterministic clock] --> PAR[Parser<br/>zero-copy, no allocation]
        PAR --> BOOK[Order book<br/>tick-indexed levels]
        BOOK --> FEAT[Feature calculator<br/>imbalance, microprice, OFI]
        FEAT --> STRAT[Market maker<br/>fair value + inventory skew]
        STRAT --> RISK[Risk checks<br/>position and loss limits]
    end

    RISK --> SIM[Exchange simulator<br/>queue position, latency, fees]
    SIM -->|fills| STRAT
    SIM -->|trades against book| BOOK

    BOOK -.->|stage timestamps| MET[(Metrics<br/>histograms p50 / p99 / p99.9)]
    PAR -.-> MET
    STRAT -.-> MET
    SIM -.-> MET

    FEAT -->|logged rows| LOG[(Feature log)]
    SIM -->|fills and PnL| RES[(Results)]
```

## 2. Research loop (offline, Python)

Nothing here runs on the hot path. The engine writes data, Python analyses it,
and the fitted signal parameters are fed back into the strategy.

```mermaid
flowchart TB
    LOG[(Feature log<br/>from engine)] --> SPLIT[Split by time<br/>train earlier, test later]
    SPLIT --> FIT[Fit signal<br/>regression on train period]
    FIT --> EVAL[Evaluate on test period<br/>R2, information coefficient,<br/>decay by horizon]
    EVAL -->|signal has edge| PARAMS[Signal parameters]
    EVAL -->|no edge| NOTE[Write honest finding]
    PARAMS --> STRAT[Market maker config]
    STRAT --> BT[Backtest run]
    BT --> REPORT[PnL split: spread, inventory, fees<br/>markout and latency sweep]
    NOTE --> REPORT
```

## 3. Data sources

Everything is free and needs no account. Raw data stays out of the repository (`data/` is
ignored); only code and aggregate results are published, with the source credited.

```mermaid
flowchart LR
    BV[Binance public data files<br/>bookTicker + aggTrades, USD-M BTCUSDT<br/>days of history] --> F[fetch_binance.py<br/>checksum verified]
    LV[Binance.US live public stream<br/>depth + trades] --> R[record_feed.py]
    F --> CB[convert_bookticker.py]
    R --> CF[convert_feed.py]
    CB --> EV[(Event files .lobev)]
    CF --> EV
    EV --> ENG[C++ replay engine]
    F --> RES[Python research<br/>concept 03]
    ENG -. same features, compared row by row .- RES
```

| Source | Detail | Used for |
|---|---|---|
| Binance public data: `bookTicker`, `aggTrades` | Best bid and ask changes and trades, many days, non-commercial licence | Signal research and the market-making study |
| Binance.US live stream | Deeper book, recorded by us | Demo with real depth, level-2 replay |
| Synthetic generators | Deterministic, any size | Tests and latency benchmarks |

## 4. Which concept owns which part

```mermaid
flowchart LR
    C01[01 order book] --> C02[02 replay and latency]
    C02 --> C03[03 signal research]
    C01 --> C04[04 market making]
    C03 --> C04
    C02 --> C04
    C04 --> C05[05 showcase]
    C03 --> C05
    C02 --> C05
    C00[00 toolchain] -.shared build flags.-> C01
    C00 -.-> C02
    C00 -.-> C04
```

## 5. Showcase layer (planned)

The demo must not disturb the thing it shows. The engine never waits for the screen:
a separate thread samples state at a fixed rate and hands it over through a lock-free
single-producer queue; if the display is slow, frames are dropped, never the engine.

```mermaid
flowchart LR
    subgraph ENGP[Engine process, pinned core]
        E[Replay + book + strategy] -->|state every 33 ms| Q{{SPSC queue}}
    end
    subgraph SIDE[Side thread]
        Q --> S[Frame encoder]
    end
    S -->|local WebSocket| UI[Browser<br/>Next.js app, canvas drawing]
    RESJ[(results JSON<br/>from concepts 03 and 04)] --> UI
```

Two modes: a **live view** of a scaled replay (order book ladder, mid and microprice,
signal, quotes, fills, inventory, PnL, live per-stage latency histogram) and a **results
dashboard** (signal decay, latency sweep, PnL split, markout). Details in
[concept 05](../concepts/05-showcase/ARCHITECTURE.md).

## 6. Rules shared by every concept

## 4. Rules shared by every concept

- Signals are fitted on earlier data and reported on later data only.
- Fills are conservative: a fill needs real traded volume past your queue position.
- Fees and latency are always applied.
- The fast order book is always checked against a simple reference implementation.
- Reported latency is internal (parse to decision) on one machine, not exchange tick-to-trade.
- Only measured numbers go in the README, together with the CPU and flags used.
