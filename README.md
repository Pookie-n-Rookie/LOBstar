# LOBSTAR

A small, honest, measured trading-engine lab: a fast C++ limit order book, a deterministic
replay engine with cycle-level latency measurement, a signal-research layer, and a
market-making backtest, with every stage measured.

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for the system diagrams.

> Status: concept 01 (order book) and concept 02 (replay and latency measurement) are
> implemented, tested and measured. The lock-free queue (part of 02) and concepts 03 and 04
> are designed (see each folder's `ARCHITECTURE.md`) but not built yet.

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

Correctness: unit tests, differential fuzzing against a simple reference book, replay
checked against that reference book, deliberate-breakage checks on the tests themselves,
ASan and UBSan, GCC and Clang builds.

## Try it

```bash
# build (see above), then:
build/concepts/02-replay-latency/gen_events data/l3.lobev 2000000 1        # synthetic stream
build/concepts/02-replay-latency/replay_tool data/l3.lobev --repeat 3 --pin 2

pip install websockets
python scripts/record_feed.py --symbol BTCUSDT --seconds 300 --out data/btc.jsonl   # public feed
python scripts/convert_feed.py data/btc.jsonl data/btc.lobev --tick 0.1 --window 20000
build/concepts/02-replay-latency/replay_tool data/btc.lobev --repeat 200
```

## Layout

| Folder | Concept |
|---|---|
| `concepts/00-toolchain` | Build smoke test (compiler, flags, sanitizers) |
| `concepts/01-order-book` | Order book and matching engine, tested against a reference book |
| `concepts/02-replay-latency` | Deterministic replay, `rdtsc` timing, latency histograms |
| `concepts/03-signal-research` | Order-flow-imbalance / microprice signals, out-of-sample tests (Python) |
| `concepts/04-market-making` | Market maker, queue-aware fill simulator, PnL and markout |
| `scripts/` | Data recorder, demo runner |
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
