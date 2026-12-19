# LOBSTAR

A small, honest, measured trading-engine lab: a fast C++ limit order book, a deterministic
replay engine with cycle-level latency measurement, a signal-research layer, and a
market-making backtest, with every stage measured.

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for the system diagrams.

> Status: concept 01 (order book), 02 (replay and latency measurement) and 03 (signal
> research on real data) are implemented, tested and measured. The lock-free queue (part of
> 02), concept 04 (market making) and concept 05 (local demo and visualizer) are designed (see
> each folder's `ARCHITECTURE.md`) but not built yet.

## Results so far

Order book, AMD Ryzen 5 5600H, GCC 13.3 `-O3 -march=native`, WSL2, shallow book, warm cache,
timing overhead subtracted (details and caveats in
[concepts/01-order-book/ARCHITECTURE.md](concepts/01-order-book/ARCHITECTURE.md)):

| Operation | p50 | p99 | p99.9 |
|---|---|---|---|
| add (rests) | 30 ns | 150 ns | 430 ns |
| add (matches) | 39 ns | 180 ns | 450 ns |
| cancel | 20 ns | 39 ns | 110 ns |

About 40 million operations per second in an untimed pass. These are internal call times,
not exchange tick-to-trade.

Replay engine, 2,000,000 synthetic order-level events, same machine, thread pinned (full
table, method and caveats in
[concepts/02-replay-latency/ARCHITECTURE.md](concepts/02-replay-latency/ARCHITECTURE.md)):

| Stage | p50 | p99 | p99.9 |
|---|---|---|---|
| apply to book | 30 ns | 341 ns | 620 ns |
| whole pipeline (decode, apply, touch, features) | 60 ns | 370 ns | 692 ns |

About 21 million events per second. Timer resolution is about 10 ns, and worst-case values
(a millisecond or more) come from the virtual machine pausing the thread.

Real data: 45 seconds of live public Binance.US depth and trades were recorded, converted,
and replayed. The final best bid and ask (price and size) match an independent Python
reconstruction exactly.

Signal research, real data: 9 days of BTCUSDT perpetual futures (about 86 million best bid/ask
updates), fitted on 6 days, left a gap day, scored only on 3 later days (full write-up and
limits in [concepts/03-signal-research/findings/FINDINGS.md](concepts/03-signal-research/findings/FINDINGS.md)):

| 1 second horizon, held-out days | Result |
|---|---|
| Book imbalance vs the next second's mid move, rank correlation | **0.38** (0.37 to 0.40 on each day) |
| Share of variance explained (out of sample) | about 5% |
| Expected move when the book is almost all bids / all asks | +7.0 / -6.5 ticks |
| Typical predicted move | 2.5 ticks, about a tenth of a basis point |

The signal is real and stable, but far smaller than a trading fee, so it is useful for
choosing where to quote, not as a standalone strategy. The research features equal the C++
engine's features exactly on 300,000 real updates.

Correctness: unit tests, differential fuzzing against a simple reference book, replay
checked against that reference book, deliberate-breakage checks on the tests themselves
(including the research code: 20 of 20 caught), ASan and UBSan, GCC and Clang builds.

## Try it

```bash
# build (see below), then:
build/concepts/02-replay-latency/gen_events data/l3.lobev 2000000 1        # synthetic stream
build/concepts/02-replay-latency/replay_tool data/l3.lobev --repeat 3 --pin 2

pip install websockets
python scripts/record_feed.py --symbol BTCUSDT --seconds 300 --out data/btc.jsonl   # public feed
python scripts/convert_feed.py data/btc.jsonl data/btc.lobev --tick 0.1 --window 20000
build/concepts/02-replay-latency/replay_tool data/btc.lobev --repeat 200

# signal research (Python 3.12, about 1 GB of downloads for 10 days)
pip install -r concepts/03-signal-research/requirements.txt
python scripts/fetch_binance.py --symbol BTCUSDT --start 2023-06-01 --days 10
python concepts/03-signal-research/src/lobstar_research/study.py
python -m unittest discover -s concepts/03-signal-research/tests
```

## Data

Free, no accounts. Raw data is never committed; only code and aggregate results, with the
source credited. Binance public data files are under Binance's non-commercial data terms:
use them for research and learning, do not redistribute them, and do not build a commercial
product on them.

## Layout

| Folder | Concept |
|---|---|
| `concepts/00-toolchain` | Build smoke test (compiler, flags, sanitizers) |
| `concepts/01-order-book` | Order book and matching engine, tested against a reference book |
| `concepts/02-replay-latency` | Deterministic replay, `rdtsc` timing, latency histograms |
| `concepts/03-signal-research` | Order-flow-imbalance / microprice signals, out-of-sample tests (Python) |
| `concepts/04-market-making` | Market maker, queue-aware fill simulator, PnL and markout (planned) |
| `concepts/05-showcase` | Local demo: live engine view and results dashboard (planned) |
| `scripts/` | Data download, recorder and converters |
| `data/`, `results/` | Recorded market data and outputs (not committed) |

## Build (WSL2 Ubuntu)

```bash
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure

# with sanitizers
cmake -S . -B build-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DLOBSTAR_SANITIZE=ON
```

## Honesty notes

- Simulated fills are conservative; fees and latency are always applied.
- Signals are fitted on earlier data and reported on later data only.
- Latency numbers are internal (parse to decision) on one machine, not exchange tick-to-trade.
