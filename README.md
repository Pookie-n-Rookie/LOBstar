<h1 align="center">LOBstar</h1>

<p align="center">
  <b>A small, honest, measured trading-engine lab.</b><br>
  A fast C++ limit order book, a deterministic replay engine, a signal study and a market maker, each checked against real data.
</p>

<p align="center">
  <img src="https://img.shields.io/badge/C++-20-00599C?style=for-the-badge&logo=cplusplus&logoColor=white" />
  <img src="https://img.shields.io/badge/Python-Offline_Research-3776AB?style=for-the-badge&logo=python&logoColor=white" />
  <img src="https://img.shields.io/badge/Next.js-Visualizer-000000?style=for-the-badge&logo=nextdotjs&logoColor=white" />
  <img src="https://img.shields.io/badge/Paper_Trading-Only-16A34A?style=for-the-badge&logoColor=white" />
  <img src="https://img.shields.io/badge/Data-Free_Public_Data-64748B?style=for-the-badge&logoColor=white" />
</p>

https://github.com/user-attachments/assets/c51948b7-9de9-45e2-a405-91f405c0637c

I built this to learn how low-latency trading systems actually work, and to **measure** each part instead of just
claiming it is fast or profitable. Where a result is disappointing, the README says so.



## Contents

| Section | Section | Section |
|:---|:---|:---|
| [Highlights](#highlights) | [What is in it](#what-is-in-it) | [What I used](#what-i-used) |
| [Done and measured](#what-is-done-and-what-i-measured) | [Quick start](#quick-start) | [The demo](#the-demo) |
| [Detailed results](#detailed-results) | [Layout](#layout) | [Data](#data) |
| [Limits](#limits-i-want-to-be-upfront-about) | [Docs](#docs) | |

## Highlights

| | Result |
|---|---|
| Order book, add an order | **30 ns** median, 150 ns at p99 |
| Replay engine, whole pipeline | about **21 million events per second** |
| Signal on real data (held-out days) | rank correlation **0.38**, real and stable, but small |
| Lock-free queue vs a mutex queue | about **4×** the throughput, about 5× faster handoff |
| Market maker, three held-out days | **−$3,571** with no signal, **+$59** with the strict signal rule, **−$96** once a 1 bp fee applies |

The last row is the honest one: the signal is real, but its edge (about 0.4 basis points) is smaller than a trading
fee, so **the market maker does not make a meaningful profit**. Numbers are from an AMD Ryzen 5 5600H, GCC 13.3
`-O3 -march=native`, WSL2.

## What is in it

Six concepts, each building on the one before. Each folder has an `architecture.png` and a `learn.md` (the same ideas
from a plain-language start). Click a name to see its diagram.

<p align="center">
  <img src="docs/images/architecture.png" alt="LOBstar architecture" width="100%">
</p>

| Concept | What it does |
|---|---|
| **[00 Toolchain](concepts/00-toolchain/architecture.png)** | One set of compiler flags and sanitizer switches for everything |
| **[01 Order book](concepts/01-order-book/architecture.png)** | Matches orders by price-time priority in nanoseconds, tested against a simple reference book |
| **[02 Replay and latency](concepts/02-replay-latency/architecture.png)** | Plays recorded data back deterministically, times every stage in CPU cycles, adds a lock-free queue |
| **[03 Signal research](concepts/03-signal-research/architecture.png)** | Asks whether book imbalance predicts the next price move, scored only on days the model never saw |
| **[04 Market making](concepts/04-market-making/architecture.png)** | A passive quoting strategy against a queue-aware simulated exchange, with fees and latency applied |
| **[05 Showcase](concepts/05-showcase/architecture.png)** | A live view of the engine and a results dashboard in Next.js |

## What I used

| | |
|---|---|
| **Languages** | C++20 (engine), Python (offline research and data conversion), TypeScript with Next.js (site), Node (bridge) |
| **Build and tools** | CMake, CTest, Ninja, GCC 13, Clang 18, clang-tidy, WSL2 Ubuntu |
| **Data** | Free public Binance BTCUSDT futures data (bookTicker and aggTrades), replayed from binary event files |
| **Engine techniques** | Limit order book with price-time priority, preallocated order pool, tick-indexed ladder, bitmap for the best price, deterministic replay, cycle-counter timing, lock-free SPSC queue, thread pinning |
| **Research and strategy** | Imbalance, microprice and order-flow features, train / gap / test split, least squares, rank correlation, passive market maker with inventory skew and risk limits, queue-aware fill simulator, markouts |
| **Testing** | Unit tests, differential fuzzing against a `std::map` reference book, ASan, UBSan, TSan, mutation checks |

## What is done and what I measured

Everything below is built and tested. Numbers are from one machine (AMD Ryzen 5 5600H, GCC 13.3 `-O3 -march=native`, WSL2).

| Concept | Done | What I measured |
|---|---|---|
| **00 Toolchain** | Shared build options; GCC, Clang, ASan + UBSan and TSan builds | All 18 tests pass in each build |
| **01 Order book** | Matching engine, 15 unit tests, differential fuzzer | Add 30 ns, cancel 20 ns (p50). Fuzzer: 5 seeds x 300,000 operations per run, plus 1M and 2M runs, always agrees with the reference book. 5 of 5 deliberate bugs caught |
| **02 Replay and latency** | Recorder, converter, deterministic replay, per-stage timing, SPSC queue, two-thread variant | About 21M events/s, whole pipeline 60 ns p50. Real data replay matches an independent Python rebuild. Queue 23M vs 6M items/s against a mutex. TSan caught 4 of 4 broken memory orderings |
| **03 Signal research** | Data download, features, train / gap / test fit, evaluation | Rank correlation 0.38 on 3 held-out days (0.37 to 0.40 each), about 5% of variance. Python and C++ features match on 300,000 updates. 20 of 20 deliberate bugs caught |
| **04 Market making** | Strategy, risk limits, queue-aware simulator, PnL and markouts | Test days: -$3,571 no signal, +$59 strict signal, -$96 with a 1 bp fee. Strategy step 31 ns median. 35 of 35 deliberate bugs caught |
| **05 Showcase** | Live view and results dashboard | About 30 snapshots per second to the browser; frames dropped and counted if it falls behind |

How to read these:

- **Rank correlation** is a score for predictions made on days the model never trained on (fitted on 1 to 6 June,
  scored on 8 to 10 June). It is a backtest, not a forecast.
- **Latency** numbers are internal call times with the data already in memory. They are not exchange tick-to-trade.
- **Fills** in the market-making result are simulated, and fee levels are my assumptions.

## Quick start

Build (WSL2 Ubuntu, or any Linux with GCC 13 or Clang 18, CMake and Ninja):

```bash
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

With sanitizers (`-DLOBSTAR_SANITIZE=ON` for ASan and UBSan, `-DLOBSTAR_TSAN=ON` for ThreadSanitizer):

```bash
cmake -S . -B build-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DLOBSTAR_SANITIZE=ON
```

Try the replay engine on a synthetic stream:

```bash
build/concepts/02-replay-latency/gen_events data/l3.lobev 2000000 1
build/concepts/02-replay-latency/replay_tool data/l3.lobev --repeat 3 --pin 2
```

## The demo

```bash
python demo/run.py --results             # results dashboard only
python demo/run.py                       # live engine view and results
python demo/run.py --preset permissive   # busier: more fills, loses money
```

<p align="center">
  <img src="docs/images/home.png" alt="LOBstar home page" width="880">
</p>

<p align="center">
  <img src="docs/images/results.png" alt="LOBstar results dashboard" width="760">
</p>

The live page shows the C++ engine replaying a recorded day: price with my quotes and fills, queue position, signal,
equity and latency of the strategy step. The engine never waits for the display; if the browser falls behind, frames
are dropped and counted. The results page draws every chart from the saved result files.

It needs the built engine, an event file and Node.js. I have run it end to end on Windows with WSL2 only, not on macOS
or native Linux.

## Detailed results

<details>
<summary><b>Order book</b>: add, match and cancel latency</summary>

AMD Ryzen 5 5600H, GCC 13.3 `-O3 -march=native`, WSL2, timing overhead subtracted. A shallow book and warm cache
flatter these numbers, and they are internal call times, not exchange tick-to-trade:

| Operation | p50 | p99 | p99.9 |
|---|---|---|---|
| add (rests) | 30 ns | 150 ns | 430 ns |
| add (matches) | 39 ns | 180 ns | 450 ns |
| cancel | 20 ns | 39 ns | 110 ns |

About 40 million operations per second in an untimed pass.
</details>

<details>
<summary><b>Replay engine</b>: 2 million synthetic events, then real data</summary>

Same machine, thread pinned:

| Stage | p50 | p99 | p99.9 |
|---|---|---|---|
| apply to book | 30 ns | 341 ns | 620 ns |
| whole pipeline (decode, apply, touch, features) | 60 ns | 370 ns | 692 ns |

About 21 million events per second. The timer resolves about 10 ns, and the worst cases (a millisecond or more) come
from the virtual machine pausing the thread, not from my code.

I also recorded 45 seconds of live public Binance.US depth and trades, converted them and replayed them. The final
best bid and ask (price and size) match an independent Python reconstruction exactly.
</details>

<details>
<summary><b>Signal research</b>: does book imbalance predict the next move?</summary>

9 days of BTCUSDT perpetual futures (about 86 million best bid/ask updates), fitted on 6 days, a gap day, then scored
only on 3 later days (full write-up and limits in
[concepts/03-signal-research/findings/FINDINGS.md](concepts/03-signal-research/findings/FINDINGS.md)):

| 1 second horizon, held-out days | Result |
|---|---|
| Book imbalance vs the next second's mid move, rank correlation | **0.38** (0.37 to 0.40 on each day) |
| Share of variance explained (out of sample) | about 5% |
| Expected move when the book is almost all bids / all asks | +7.0 / −6.5 ticks |
| Typical predicted move | 2.5 ticks, about a tenth of a basis point |

The signal is real and stable, but far smaller than a trading fee, so it is useful for choosing where to quote, not as
a strategy on its own. The research features equal the C++ engine's features exactly on 300,000 real updates.
</details>

<details>
<summary><b>Lock-free queue</b>: against a mutex queue, and in a two-thread pipeline</summary>

Single producer, single consumer, two pinned threads, same machine: about 4 times the throughput of a mutex queue (23
against 6 million items/s) and about 5 times faster handoff at the median (about 133 against 665 ns). It passes
ThreadSanitizer, and I checked that the sanitizer catches each memory ordering I deliberately weakened.

A two-thread replay pipeline gives results identical to the single-thread replay, but it is **not** faster, because
the book thread does nearly all the work. Tail latencies are dominated by the virtual machine's scheduler. Details in
[concepts/02-replay-latency/learn.md](concepts/02-replay-latency/learn.md).
</details>

<details open>
<summary><b>Market making</b>: the honest negative result</summary>

A passive maker on BTCUSDT perpetuals, using that signal and a simulator that models queue position at the best level.
I chose parameters on 2 days and scored them on 3 later days (full write-up, charts and limits in
[concepts/04-market-making/findings/FINDINGS.md](concepts/04-market-making/findings/FINDINGS.md)):

| Three held-out days, zero fees | Equity |
|---|---|
| No signal, always join the best price | −$3,571 |
| Signal on, join unless it says no | −$404 |
| Signal on, strict entry (chosen on the train days) | +$59 |
| Same, with a 1 basis point maker fee | −$96 |

The signal's value is mostly in telling the maker when not to quote. The gross edge is about 0.4 basis points of
traded notional, so any realistic fee removes it. The fee levels are my assumptions and I have not verified them. The
strategy step (signal, decision, order handling) takes a median of about 31 ns per update on this machine, with the
data already in memory.
</details>

<details>
<summary><b>Correctness checks</b></summary>

Unit tests, differential fuzzing against a simple reference book, replay checked against that reference book,
deliberate-breakage checks on the tests themselves (research code: 20 of 20 caught; market-making code: 35 of 35
caught), ASan and UBSan, ThreadSanitizer on the queue, and GCC and Clang builds.
</details>

## Reproduce the research

```bash
pip install websockets
python scripts/record_feed.py --symbol BTCUSDT --seconds 300 --out data/btc.jsonl
python scripts/convert_feed.py data/btc.jsonl data/btc.lobev --tick 0.1 --window 20000
build/concepts/02-replay-latency/replay_tool data/btc.lobev --repeat 200

# signal research (Python 3.12, about 1 GB of downloads for 10 days)
pip install -r concepts/03-signal-research/requirements.txt
python scripts/fetch_binance.py --symbol BTCUSDT --start 2023-06-01 --days 10
python concepts/03-signal-research/src/lobstar_research/study.py
python -m unittest discover -s concepts/03-signal-research/tests

# market making: convert a day (quotes + trades) and backtest it
python scripts/convert_bookticker.py data/raw/bookTicker/BTCUSDT-bookTicker-2023-06-08.zip data/events/2023-06-08.lobev \
    --trades data/raw/aggTrades/BTCUSDT-aggTrades-2023-06-08.zip
build/concepts/04-market-making/mm_backtest concepts/03-signal-research/findings/signal.json \
    data/events/2023-06-08.lobev --beta 1 --tolerance -10
```

## Layout

| Folder | What is in it |
|---|---|
| `concepts/00-toolchain` | Build smoke test (compiler, flags, sanitizers) |
| `concepts/01-order-book` | Order book and matching engine, tested against a reference book |
| `concepts/02-replay-latency` | Deterministic replay, `rdtsc` timing, latency histograms, lock-free queue |
| `concepts/03-signal-research` | Order-flow-imbalance and microprice signals, out-of-sample tests (Python) |
| `concepts/04-market-making` | Market maker, queue-aware fill simulator, PnL and markout, with measured results |
| `concepts/05-showcase` | Live engine stream and the Next.js app (live view and results dashboard) |
| `demo/` | `run.py`: one command to start the engine, the bridge and the web app |
| `docs/` | Architecture diagram |
| `scripts/` | Data download, recorder and converters |
| `data/`, `results/` | Recorded market data and outputs (not committed) |

## Data

Free, no accounts. I never commit raw data; only code and aggregate results, with the source credited. Binance public
data files are under Binance's non-commercial data terms: use them for research and learning, do not redistribute
them, and do not build a commercial product on them.

## Limits I want to be upfront about

- Three test days, one instrument, one quiet month. Nothing here is statistically significant.
- The public history has only the best price level, so queue position is an approximation, and it is the biggest
  assumption in the market-making result.
- In the replay my orders never move the market.
- Simulated fills are conservative, and fees and latency are always applied. Fee levels are assumptions.
- I fit signals on earlier data and report them on later data only.
- Latency numbers are internal (parse to decision) on one machine, not exchange tick-to-trade.
- The two-thread pipeline is exact but not faster; the lock-free queue's win shows up in the micro-benchmark, not in
  this workload.

<details>
<summary><b>Words used in these docs</b></summary>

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

</details>

## Docs
### Learning Based Project
- Per concept: `architecture.png` and `learn.md`, in each `concepts/` folder
- [Signal research findings](concepts/03-signal-research/findings/FINDINGS.md) and
  [market-making findings](concepts/04-market-making/findings/FINDINGS.md)
