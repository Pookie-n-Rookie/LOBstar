# LOBSTAR

A small, honest, measured trading-engine lab: a fast C++ limit order book, a deterministic
replay engine with cycle-level latency measurement, a signal-research layer, and a
market-making backtest, with every stage measured.

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for the system diagrams.

> Status: concept 01 (order book) is implemented, tested and benchmarked. Concepts 02 to 04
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

Correctness: unit tests, differential fuzzing against a simple reference book, ASan and
UBSan, GCC and Clang builds.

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
