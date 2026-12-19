# 02 Replay and Latency: Architecture

**Job:** feed recorded market data into the engine deterministically, and measure how
long each stage takes in CPU cycles.

Status: planned. Nothing here is implemented yet.

## 1. Components

```mermaid
flowchart LR
    REC[Recorder script<br/>public websocket to binary file]
    FILE[(Binary event file)]
    RDR[File reader<br/>memory-mapped]
    CLK[Replay clock<br/>fast or real-time scaled]
    PRS[Parser<br/>packed structs, no copy]
    OUT[Events to order book]
    TSC[Cycle counter<br/>calibrated to nanoseconds]
    HST[Histogram<br/>log-linear buckets]
    RPT[Report<br/>p50, p99, p99.9, max]

    REC --> FILE --> RDR --> CLK --> PRS --> OUT
    PRS -. stamp .-> TSC
    OUT -. stamp .-> TSC
    TSC --> HST --> RPT
```

## 2. Event format

Fixed-size, little-endian, packed structs so parsing is a cast, not a decode.

```
header   : type (1 byte), size (1 byte), local receive time (8 bytes)
Add      : order id, side, price in ticks, quantity
Cancel   : order id
Modify   : order id, new quantity (and price if changed)
Trade    : price, quantity, aggressor side
```

The format is our own. The recorder converts the public feed into it, so the engine
never parses text or JSON on the hot path.

## 3. Determinism

- The same file and the same build always produce the same sequence of book states.
- Time inside the engine comes from the replay clock (the event's own timestamp), not
  the wall clock, so strategy behaviour does not depend on how fast the machine is.
- Wall-clock cycle counts are used only for measuring stage cost.

Replay modes:
- **Fast:** as quickly as possible, for benchmarking and tests.
- **Scaled real-time:** sleeps between events, for demo recordings.

## 4. Measuring latency

```mermaid
flowchart LR
    T0[t0 event read] --> T1[t1 parsed] --> T2[t2 book updated] --> T3[t3 decision made]
```

- Stage cost is `t(n+1) - t(n)` in cycles, converted with `ns = cycles / GHz`.
- The cycle counter is calibrated against a wall clock at startup and checked for
  stability (constant-rate counter required).
- Samples go into a log-linear histogram (small buckets for small values, wider ones
  for large), so memory stays fixed and percentiles are cheap to read.
- Warm-up events are discarded, and the run reports the worst case as well as
  percentiles, because tail latency is the interesting number.
- The timing calls themselves cost cycles. The overhead is measured once and reported.

## 5. Later phase: threads and a lock-free queue

```mermaid
flowchart LR
    subgraph A[Thread 1, pinned core]
        FH[Reader and parser]
    end
    Q{{SPSC ring buffer<br/>power-of-two size}}
    subgraph B[Thread 2, pinned core]
        BK[Book and strategy]
    end
    FH -->|write slot, then release-store tail| Q
    Q -->|acquire-load tail, read slot, store head| BK
```

- One producer and one consumer, so head and tail each have a single writer.
- `head` and `tail` sit on separate cache lines to avoid false sharing.
- Index wrap is `i & (capacity - 1)`.
- Verified with ThreadSanitizer and compared against a mutex-based queue.

This stays out of version one so the single-threaded path is correct and measured first.

## 6. Planned files

```
include/lobstar/events.hpp        packed event structs
include/lobstar/replay.hpp        reader, clock
include/lobstar/timing.hpp        cycle counter, calibration
include/lobstar/histogram.hpp
include/lobstar/spsc_queue.hpp    later phase
src/replay.cpp
tests/test_parse.cpp              round trip and truncated-file cases
tests/test_histogram.cpp          known inputs, known percentiles
tests/test_spsc.cpp               later phase
bench/bench_replay.cpp
scripts/record_feed.py            public feed to binary file
```

## 7. Measured later (not claimed yet)

Events per second in fast replay, per-stage latency percentiles, timing overhead, and
the effect of the queue versus a mutex.
