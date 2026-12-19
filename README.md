# LOBstar

I built a small trading-engine lab to learn how these systems actually work and to measure them honestly:
a fast C++ limit order book, a deterministic replay engine with cycle-level latency timing, a signal study
on real market data, a market-making backtest with a queue-aware simulator, and a local visualizer that
shows the engine running. Every stage is measured, and where a result is disappointing I say so.

The engine is C++20. Python is used only offline, for research. System diagrams are in
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

> Status: all five concepts are built, tested and measured: the order book (01), replay and latency
> (02, including a lock-free queue checked with ThreadSanitizer), signal research on real data (03),
> market making (04) and the local demo (05: a live engine view and a results dashboard in Next.js). I have
> run the demo end to end on Windows with the engine inside WSL2; I have not tried macOS or native Linux.

## What I measured

Order book on an AMD Ryzen 5 5600H, GCC 13.3 `-O3 -march=native`, WSL2, shallow book, warm cache, timing
overhead subtracted (details and caveats in
[concepts/01-order-book/ARCHITECTURE.md](concepts/01-order-book/ARCHITECTURE.md)):

| Operation | p50 | p99 | p99.9 |
|---|---|---|---|
| add (rests) | 30 ns | 150 ns | 430 ns |
| add (matches) | 39 ns | 180 ns | 450 ns |
| cancel | 20 ns | 39 ns | 110 ns |

That is about 40 million operations per second in an untimed pass. These are internal call times, not
exchange tick-to-trade.

Replay engine on 2,000,000 synthetic order-level events, same machine, thread pinned (full table, method
and caveats in [concepts/02-replay-latency/ARCHITECTURE.md](concepts/02-replay-latency/ARCHITECTURE.md)):

| Stage | p50 | p99 | p99.9 |
|---|---|---|---|
| apply to book | 30 ns | 341 ns | 620 ns |
| whole pipeline (decode, apply, touch, features) | 60 ns | 370 ns | 692 ns |

About 21 million events per second. The timer resolves about 10 ns, and the worst cases (a millisecond or
more) come from the virtual machine pausing the thread, not from my code.

I recorded 45 seconds of live public Binance.US depth and trades, converted them and replayed them. The
final best bid and ask (price and size) match an independent Python reconstruction exactly.

**Signal research, real data.** I used 9 days of BTCUSDT perpetual futures (about 86 million best bid/ask
updates), fitted on 6 days, left a gap day, and scored only on 3 later days (full write-up and limits in
[concepts/03-signal-research/findings/FINDINGS.md](concepts/03-signal-research/findings/FINDINGS.md)):

| 1 second horizon, held-out days | Result |
|---|---|
| Book imbalance vs the next second's mid move, rank correlation | **0.38** (0.37 to 0.40 on each day) |
| Share of variance explained (out of sample) | about 5% |
| Expected move when the book is almost all bids / all asks | +7.0 / -6.5 ticks |
| Typical predicted move | 2.5 ticks, about a tenth of a basis point |

The signal is real and stable, but far smaller than a trading fee, so it is useful for choosing where to
quote, not as a strategy on its own. The research features equal the C++ engine's features exactly on
300,000 real updates.

**Lock-free queue** (single producer, single consumer, two pinned threads, same machine): about 4 times
the throughput of a mutex queue (23 against 6 million items/s) and about 5 times faster handoff at the
median (about 133 against 665 ns). It passes ThreadSanitizer, and I checked that the sanitizer catches each
memory ordering I deliberately weakened. A two-thread replay pipeline gives results identical to the
single-thread replay, but it is **not** faster, because the book thread does nearly all the work. Tail
latencies are dominated by the virtual machine's scheduler. Details in
[concepts/02-replay-latency/ARCHITECTURE.md](concepts/02-replay-latency/ARCHITECTURE.md).

**Market making, real data.** A passive maker on BTCUSDT perpetuals, using that signal and a simulator that
models queue position at the best level. I chose parameters on 2 days and scored them on 3 later days (full
write-up, charts and limits in
[concepts/04-market-making/findings/FINDINGS.md](concepts/04-market-making/findings/FINDINGS.md)).
**It does not make a meaningful profit**, and I report it as it is:

| Three held-out days, zero fees | Equity |
|---|---|
| No signal, always join the best price | -$3,571 |
| Signal on, join unless it says no | -$404 |
| Signal on, strict entry (chosen on the train days) | +$59 |
| Same, with a 1 basis point maker fee | -$96 |

The signal's value is mostly in telling the maker when not to quote. The gross edge is about 0.4 basis
points of traded notional, so any realistic fee removes it. The fee levels are my assumptions and I have not
verified them. The strategy step (signal, decision, order handling) takes a median of about 31 ns per
update on this machine, with the data already in memory.

**Correctness.** Unit tests, differential fuzzing against a simple reference book, replay checked against
that reference book, deliberate-breakage checks on the tests themselves (research code: 20 of 20 caught;
market-making code: 35 of 35 caught), ASan and UBSan, and GCC and Clang builds.

## The demo

```bash
python demo/run.py --results             # results dashboard only
python demo/run.py                       # live engine view + results (needs the built engine and an event file)
python demo/run.py --preset permissive   # busier variant: more fills, loses money
```

The live page shows the C++ engine replaying a recorded day: the price with my quotes and fills, my queue
position at the best bid and ask, the signal, equity and position, and the latency of the strategy step. The
engine never waits for the display; if the browser falls behind, frames are dropped and counted. The results
page draws every chart from the saved result files, so nothing on it is typed in by hand.

It needs Node.js. On Windows the engine runs inside WSL2, and the launcher checks everything and says what is
missing.

## Try the rest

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

# market making: convert a day (quotes + trades) and backtest it
python scripts/convert_bookticker.py data/raw/bookTicker/BTCUSDT-bookTicker-2023-06-08.zip data/events/2023-06-08.lobev \
    --trades data/raw/aggTrades/BTCUSDT-aggTrades-2023-06-08.zip
build/concepts/04-market-making/mm_backtest concepts/03-signal-research/findings/signal.json \
    data/events/2023-06-08.lobev --beta 1 --tolerance -10
```

## Data

Free, no accounts. I never commit raw data; only code and aggregate results, with the source credited.
Binance public data files are under Binance's non-commercial data terms: use them for research and learning,
do not redistribute them, and do not build a commercial product on them.

## Layout

| Folder | Concept |
|---|---|
| `concepts/00-toolchain` | Build smoke test (compiler, flags, sanitizers) |
| `concepts/01-order-book` | Order book and matching engine, tested against a reference book |
| `concepts/02-replay-latency` | Deterministic replay, `rdtsc` timing, latency histograms, lock-free queue |
| `concepts/03-signal-research` | Order-flow-imbalance / microprice signals, out-of-sample tests (Python) |
| `concepts/04-market-making` | Market maker, queue-aware fill simulator, PnL and markout, with measured results |
| `concepts/05-showcase` | Live engine stream and the Next.js app (live view and results dashboard) |
| `demo/` | `run.py`: one command to start the engine, the bridge and the web app |
| `scripts/` | Data download, recorder and converters |
| `data/`, `results/` | Recorded market data and outputs (not committed) |

Each concept folder has an `ARCHITECTURE.md` (how it is built, with diagrams and measured results) and a `learn.md`
(the same ideas from a plain-language start to the details, with a quiz and a code map).

## Build (WSL2 Ubuntu)

```bash
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure

# with sanitizers
cmake -S . -B build-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DLOBSTAR_SANITIZE=ON
```

## Limits I want to be upfront about

- Three test days, one instrument, one quiet month. Nothing here is statistically significant.
- The public history has only the best price level, so queue position is an approximation, and it is the
  biggest assumption in the market-making result.
- In the replay my orders never move the market.
- Simulated fills are conservative, and fees and latency are always applied. Fee levels are assumptions.
- I fit signals on earlier data and report them on later data only.
- Latency numbers are internal (parse to decision) on one machine, not exchange tick-to-trade.
- The pipeline with two threads is exact but not faster; the lock-free queue's win shows up in the
  micro-benchmark, not in this workload.

## What I would do next

Deeper book levels (needs paid depth data), a second instrument to test whether the result holds, and a
continuous-integration job that runs the sanitizer builds on every change.
