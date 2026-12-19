# LOBstar: how it fits together

[← Back to the README](../README.md)

This page is the map. Each concept folder has its own `ARCHITECTURE.md` (how it is built) and `learn.md` (the same
ideas explained from the very beginning). Diagrams are Mermaid, so they render on GitHub and in VS Code.

![LOBstar high-level design](images/architecture.png)

<sub>Editable source: [`lobstar-architecture.excalidraw`](lobstar-architecture.excalidraw). Open it at excalidraw.com.
The Mermaid diagrams below zoom into each part.</sub>

## 1. In one minute

A stock or crypto exchange keeps a list of everyone who wants to buy and sell, at every price. That list is the
**limit order book**. LOBstar is a small lab that builds the pieces of a trading system around that list, and
**measures** each piece instead of just claiming it works.

It is built in five steps. Each step uses the one before it.

| Step | Folder | The question it answers | Where it stands |
|---|---|---|---|
| 0 | [`00-toolchain`](../concepts/00-toolchain/ARCHITECTURE.md) | Do I build and measure everything the same way? | Done |
| 1 | [`01-order-book`](../concepts/01-order-book/ARCHITECTURE.md) | Can I keep and match orders in nanoseconds? | Done: add 30 ns, cancel 20 ns (median) |
| 2 | [`02-replay-latency`](../concepts/02-replay-latency/ARCHITECTURE.md) | Can I replay real data exactly, and time every step? | Done: about 21 million events/s, plus a lock-free queue |
| 3 | [`03-signal-research`](../concepts/03-signal-research/ARCHITECTURE.md) | Does the shape of the book predict the next price move? | Done: yes, rank correlation 0.38, but small |
| 4 | [`04-market-making`](../concepts/04-market-making/ARCHITECTURE.md) | Can a simulated market maker profit from that signal? | Done: honest negative, fees erase the edge |
| 5 | [`05-showcase`](../concepts/05-showcase/ARCHITECTURE.md) | Can I watch the engine run, without slowing it down? | Done: live view and results dashboard |

## 2. The big picture

```mermaid
flowchart LR
    DATA[(Recorded public<br/>market data)] --> CONV[Converter<br/>Python]
    CONV --> EV[(Event files)]

    EV --> ENG
    subgraph ENG[C++ engine]
        REP[Replay] --> BOOK[Order book] --> FEAT[Features] --> STRAT[Market maker] --> SIM[Simulated exchange]
    end

    DATA --> PY[Research<br/>Python]
    PY -->|fitted signal| STRAT
    ENG -->|snapshots, never blocking| BR[Bridge]
    BR --> WEB[Browser<br/>live view]
    ENG -->|result files| DASH[Results dashboard]
    PY -->|result files| DASH
```

In words: public data is recorded and converted to a compact file. The C++ engine replays that file through the order
book, computes features, runs the strategy and scores it against a simulated exchange. Python studies the same data
offline and hands the engine a fitted signal. Everything the engine and Python measure ends up in result files, and
the browser only displays them.

## 3. Inside the engine (the hot path)

This is the part that has to be fast. One pipeline, and every stage is timestamped with the CPU cycle counter, so
latency is reported per stage.

```mermaid
flowchart LR
    REP[Replay<br/>deterministic clock] --> PAR[Parser<br/>zero-copy, no allocation]
    PAR --> BOOK[Order book<br/>tick-indexed levels]
    BOOK --> FEAT[Features<br/>imbalance, microprice, flow]
    FEAT --> STRAT[Market maker<br/>fair value, inventory skew]
    STRAT --> RISK[Risk checks<br/>position and loss limits]
    RISK --> SIM[Exchange simulator<br/>queue position, latency, fees]
    SIM -->|fills| STRAT
    SIM -->|trades against book| BOOK
    SIM -->|fills and PnL| RES[(Results)]
    BOOK -.->|stage timestamps| MET[(Latency histograms<br/>p50, p99, p99.9)]
    STRAT -.-> MET
```

Solid arrows are data. Dotted arrows are measurements, which never change what the engine does.

## 4. The research loop (offline, Python)

Nothing here runs on the hot path. Python reads recorded data, fits a signal on earlier days, and scores it on later
days it has never seen.

```mermaid
flowchart TB
    DAYS[(Recorded days)] --> SPLIT[Split by time<br/>train earlier, test later]
    SPLIT --> FIT[Fit the signal<br/>on the train days]
    FIT --> EVAL[Score on the test days<br/>correlation, variance explained,<br/>decay by horizon]
    EVAL -->|has an edge| PARAMS[Signal parameters<br/>signal.json]
    EVAL -->|no edge| NOTE[Write the honest finding]
    PARAMS --> BT[Market-making backtest]
    BT --> REPORT[PnL split: spread, inventory, fees<br/>markouts, latency sweep]
    NOTE --> REPORT
```

## 5. Where the data comes from

Everything is free and needs no account. Raw data stays out of the repository (`data/` is ignored). Only code and
aggregate results are published, with the source credited.

```mermaid
flowchart LR
    BV[Binance public data files<br/>bookTicker + aggTrades<br/>USD-M BTCUSDT] --> F[fetch_binance.py<br/>checksum verified]
    LV[Binance.US live public stream<br/>depth + trades] --> R[record_feed.py]
    F --> CB[convert_bookticker.py]
    R --> CF[convert_feed.py]
    CB --> EV[(Event files .lobev)]
    CF --> EV
    EV --> ENG[C++ replay engine]
    F --> RES[Python research]
    ENG -. same features, compared row by row .- RES
```

| Source | What it is | Used for |
|---|---|---|
| Binance public data: `bookTicker`, `aggTrades` | Best bid and ask changes, and trades, for many days. Non-commercial licence | The signal study and the market-making study |
| Binance.US live stream | A deeper book, recorded by me | Level-2 replay and its checks |
| Synthetic generators | Deterministic streams of any size | Tests and latency benchmarks |

## 6. How the live demo stays out of the engine's way

The demo must not disturb the thing it shows. The engine never waits for the screen: it drops a small snapshot into a
lock-free queue and carries on. A separate thread reads the queue and writes the frames out. If the screen is slow,
frames are dropped and counted. The engine is never the one that waits.

```mermaid
flowchart LR
    subgraph ENGP[Engine process]
        E[Replay, book, strategy] -->|snapshot every 33 ms| Q{{Lock-free queue}}
    end
    Q --> S[Side thread<br/>JSON lines over local TCP]
    S --> B[Bridge<br/>Node]
    B -->|WebSocket| UI[Browser<br/>canvas drawing]
    RESJ[(Result files<br/>from steps 3 and 4)] --> RP[Results page<br/>server-rendered charts]
```

Two views: a **live view** (price with my quotes and fills, queue position, signal, equity and position, strategy-step
latency) and a **results dashboard** (every chart drawn from the saved result files). Details in
[concept 05](../concepts/05-showcase/ARCHITECTURE.md).

## 7. Which step depends on which

```mermaid
flowchart LR
    C00[00 toolchain] -.shared build flags.-> C01[01 order book]
    C00 -.-> C02[02 replay and latency]
    C00 -.-> C04[04 market making]
    C01 --> C02
    C01 --> C04
    C02 --> C04
    C03[03 signal research] --> C04
    C02 --> C03
    C04 --> C05[05 showcase]
    C03 --> C05
    C02 --> C05
```

If you want to read the project in order, follow the numbers. If you only have ten minutes, read the
[README](../README.md), then concept 04's findings, then this page.

## 8. Rules every step follows

- Signals are fitted on earlier data and reported on later data only.
- Fills are conservative: a fill needs real traded volume past my place in the queue.
- Fees and latency are always applied.
- The fast order book is always checked against a simple reference implementation.
- Reported latency is internal (parse to decision) on one machine. It is not exchange tick-to-trade.
- Only measured numbers go in the README, together with the CPU and flags used.

## 9. Words used in these docs

| Word | Meaning |
|---|---|
| Order book | The list of buy and sell orders waiting at each price |
| Bid / ask | The best price someone will buy at / sell at. The ask is higher |
| Spread | The gap between the ask and the bid |
| Tick | The smallest price step (here $0.10) |
| Mid price | The halfway point between bid and ask |
| Imbalance | How lopsided the book is: more waiting buyers or more waiting sellers |
| Market maker | A trader who keeps both a bid and an ask in the book and earns the spread |
| Queue position | Orders at one price fill in arrival order, so late arrivals wait behind earlier ones |
| Adverse selection | The fills a maker gets are biased towards the bad ones, because informed traders pick them off |
| Markout | How far the price moved after a fill. Negative means it moved against the maker |
| Latency percentile | p99 means 99 of every 100 timings were at or below this value |
| Lock-free queue | A handoff between two threads that never makes either of them wait for a lock |
