# LOBSTAR Architecture

Status legend: every box below is **planned** unless the README says otherwise.
Diagrams are Mermaid and render on GitHub and in VS Code.

## 1. Hot path: from market data to orders

One deterministic pipeline. Every arrow is timestamped with the CPU cycle counter,
so latency can be reported per stage.

```mermaid
flowchart LR
    subgraph SRC[Market data]
        REC[(Recorded files<br/>Binance public feed)]
        GEN[Synthetic generator]
    end

    REC --> REP
    GEN --> REP

    subgraph ENG[C++ engine]
        REP[Replay<br/>deterministic clock] --> PAR[Parser<br/>zero-copy, no allocation]
        PAR --> BOOK[Order book<br/>tick-indexed levels,<br/>O1 add / cancel / modify]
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
and the winning signal parameters are fed back into the strategy.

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

## 3. Threading model

Single symbol first. The queue is the only thing the threads share.

```mermaid
flowchart LR
    subgraph T1[Thread 1 - pinned core A]
        FH[Feed handler<br/>read + parse]
    end
    Q{{SPSC ring buffer<br/>lock-free, power-of-two size}}
    subgraph T2[Thread 2 - pinned core B]
        BK[Book update] --> ST[Strategy] --> OUT[Order out]
    end
    FH -->|release store tail| Q
    Q -->|acquire load tail| BK
    METR[(Per-thread metrics<br/>merged after the run)]
    FH -.-> METR
    OUT -.-> METR
```

The queue and threading are a later phase. Version one runs single-threaded so the
order book can be verified first.

## 4. Order book internals

```mermaid
flowchart TB
    subgraph SIDE[Each side: bids and asks]
        LV[Price levels array<br/>index = price - base / tick]
        BM[Bitmap of non-empty levels<br/>best price in a few instructions]
        FIFO[Per-level FIFO<br/>intrusive list, oldest first]
    end
    POOL[Order pool<br/>preallocated slots, free list]
    IDX[Order ID table<br/>id to slot, O1 cancel]

    LV --> FIFO
    BM --> LV
    FIFO --> POOL
    IDX --> POOL
```

## 5. Concept folders to components

| Folder | Components |
|---|---|
| `concepts/00-toolchain` | Build and flags smoke test |
| `concepts/01-order-book` | Order book, order pool, reference book, fuzz tests |
| `concepts/02-replay-latency` | Replay, parser, timing, histograms |
| `concepts/03-signal-research` | Feature analysis, regression, plots (Python) |
| `concepts/04-market-making` | Strategy, risk checks, exchange simulator, PnL and markout |

## 6. Correctness and honesty rules

```mermaid
flowchart LR
    FAST[Fast order book] --> DIFF{Same book state<br/>and fills?}
    REFB[Tiny reference book<br/>std::map] --> DIFF
    OPS[Millions of random<br/>operations] --> FAST
    OPS --> REFB
    DIFF -->|yes| OK[Pass]
    DIFF -->|no| FAIL[Fail with seed to reproduce]
```

- Signals are fitted on earlier data and reported on later data only.
- Fills are conservative: a fill needs real traded volume past your queue position.
- Fees and latency are always applied.
- Reported latency is internal (parse to decision) on one machine, not exchange tick-to-trade.
