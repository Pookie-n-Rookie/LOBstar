# LOBSTAR

A small, honest, measured trading-engine lab: a fast C++ limit order book, a deterministic
replay engine with cycle-level latency measurement, a signal-research layer, and a
market-making backtest, with every stage measured.

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for the system diagrams.

> Status: scaffolding. Numbers and results will be added as each concept is finished.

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
