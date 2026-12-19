# 02 Replay and Latency: Architecture

**Job:** feed recorded market data into the engine deterministically, and measure how
long each stage takes in CPU cycles.

Status: **implemented and tested** (file format, replay engine, timing, histogram, level-2
adapter, synthetic generators, live recorder and converter). **Not built yet:** the
lock-free queue and two-thread pipeline (section 6), which is the next step for this concept.

## 1. Components

```mermaid
flowchart LR
    LIVE[Public exchange feed<br/>websocket + REST snapshot]
    REC[record_feed.py<br/>raw JSON lines]
    CNV[convert_feed.py<br/>synchronise, ticks, lots]
    GEN[gen_events<br/>synthetic order-level or level-2]
    FILE[(Event file .lobev<br/>64-byte header + 32-byte records)]
    RDR[EventFile<br/>memory-mapped, validated]
    DEC[decode<br/>validate record]
    APP[apply<br/>order book or level adapter]
    TOP[touch<br/>best bid / ask and sizes]
    FEA[features<br/>mid, imbalance, microprice]
    TSC[Cycle counter<br/>calibrated, overhead removed]
    HST[Histograms<br/>one per stage]
    RPT[replay_tool report]

    LIVE --> REC --> CNV --> FILE
    GEN --> FILE
    FILE --> RDR --> DEC --> APP --> TOP --> FEA
    DEC -. t1 .-> TSC
    APP -. t2 .-> TSC
    TOP -. t3 .-> TSC
    FEA -. t4 .-> TSC
    TSC --> HST --> RPT
```

## 2. Event file

Fixed-size, little-endian. A 64-byte header, then 32-byte records. "Parsing" is a cast.

```
Event (32 bytes)   ts_ns u64 | id u64 | price i32 | qty u32 | type u8 | side u8 | 6 zero bytes
Header (64 bytes)  magic "LOBEV001" | version | event_size | event_count |
                   min_price | num_levels | max_orders | reserved | tick_size | qty_unit | reserved

Types   1 Add        id, side, price, qty
        2 Cancel     id                    (other fields ignored)
        3 Modify     id, price, qty        (qty 0 means cancel)
        4 Market     id, side, qty
        5 LevelSet   side, price, qty      (level-2: "this level now holds qty")
        6 Trade      side, price, qty      (information only: no effect on the book)
```

`EventFile::open` rejects a file with the wrong magic, version or record size, or whose
size is not exactly `64 + count * 32`. Prices are integer ticks and quantities integer lots;
`tick_size` and `qty_unit` in the header record what they mean in real units.

## 3. Level-2 adapter

Public feeds give level-2 data (total size per price), but the book is order-level. The
adapter keeps one synthetic order per (side, price). A new level removes any opposite
levels it would cross first, so the book never generates false trades. Queue positions
derived from level-2 data are therefore approximate.

## 4. Determinism and clocks

- Same file and same build give the same sequence of book states and fills. A checksum over
  every fill is compared across repeats and against the reference book from concept 01.
- Time inside the replay is the event's own timestamp, never the wall clock.
- **Fast mode** runs as quickly as possible. **Scaled mode** waits so events arrive at
  `recorded gap / speed`. Waits over 3 ms sleep until 2 ms before the target and spin the
  rest, because the WSL sleep timer can overshoot by milliseconds.

## 5. Measuring latency

```mermaid
flowchart LR
    T0[t0] -->|decode| T1[t1] -->|apply| T2[t2] -->|touch| T3[t3] -->|features| T4[t4]
```

- Stage cost is the difference between two cycle readings, converted with a calibrated
  `cycles per nanosecond`. Each reading is fenced (`lfence`, `rdtsc`, `lfence`).
- The cost of one reading (about 66 cycles, 20 ns here) is measured and subtracted from
  every stage. Resolution is about 10 ns on this machine, so smaller values read as zero.
- Values go into a log-linear histogram: exact below 256, then 128 sub-buckets per power
  of two, so error stays below 0.8% with a fixed 58 KB of memory.
- The first 10% of events are warm-up and not recorded. The thread can be pinned to a core.
- The tool checks and prints whether the TSC is reported as invariant.
- Closed-loop: each event waits for the previous one, so this measures service time and
  does not model queueing delay during a stall (coordinated omission).

## 6. Not built yet: threads and a lock-free queue

```mermaid
flowchart LR
    subgraph A[Thread 1, pinned core]
        FH[Reader and decode]
    end
    Q{{SPSC ring buffer<br/>power-of-two size}}
    subgraph B[Thread 2, pinned core]
        BK[Book and strategy]
    end
    FH -->|write slot, then release-store tail| Q
    Q -->|acquire-load tail, read slot, store head| BK
```

- One producer and one consumer, so `head` and `tail` each have a single writer.
- `head` and `tail` on separate cache lines to avoid false sharing; wrap is `i & (capacity - 1)`.
- To be verified with ThreadSanitizer and compared against a mutex-based queue.

## 7. Files

```
include/lobstar/events.hpp        Event, FileHeader, EventType
include/lobstar/event_file.hpp    EventFile (mmap), write_event_file
include/lobstar/timing.hpp        cycles(), calibration, overhead, TSC check, pinning
include/lobstar/histogram.hpp     log-linear histogram
include/lobstar/level_adapter.hpp level-2 to order-level
include/lobstar/features.hpp      top of book, mid, imbalance, microprice
include/lobstar/replay.hpp        replay loop, stage timing, scaled pacing
include/lobstar/event_gen.hpp     synthetic order-level and level-2 streams
src/event_file.cpp, src/timing.cpp, src/event_gen.cpp
tools/gen_events.cpp              write a synthetic event file
tools/replay_tool.cpp             replay a file and report latency per stage
tools/feature_dump.cpp            replay and write the engine's features at marked update
                                  boundaries (used to check the Python research code, concept 03)
tests/test_events.cpp             layout, round trip, damaged files, generator determinism
tests/test_histogram.cpp          exactness, error bound, percentiles vs sorted data, merge
tests/test_replay.cpp             hand-checked stream, adapter, replay vs reference book,
                                  level-2 state, determinism, features, scaled pacing
tests/test_convert_feed.py        converter against a hand-written recording
scripts/record_feed.py            record the public feed (websockets)
scripts/convert_feed.py           recording to event file (standard library only)
scripts/convert_bookticker.py     Binance bookTicker files to event file (numpy; used by concept 03)
```

## 8. Verification done

- 4 test programs (31 test cases) plus the existing concept 01 tests: 11 CTest entries, all
  passing in GCC release, GCC with ASan and UBSan, and Clang. clang-tidy bugprone and
  performance checks report nothing in the new sources.
- Replay of 200,000 generated order-level events matches the reference book from concept 01
  on every fill (checksum) and on the final book.
- Level-2 replay of 100,000 generated events reproduces the feed's final level state exactly,
  with zero fills and zero rejections.
- Mutation checks: 10 deliberately broken versions of the new code (histogram indexing and
  percentile rank, adapter crossing removal, forgotten trade clearing, cancel decoded as modify,
  file size check removed, scaled mode not waiting, swapped microprice weights, timing path
  changing behaviour, warm-up recording skipped). The first 9 were run first and 3 escaped; two
  were real gaps in the tests and one was a weak mutant. After fixing, all 10 are caught.
- Bugs found by writing the converter tests: ordering the merged timeline by receive timestamp
  instead of file position, and dropping trades that arrived after the last depth update.
- **Second real-data check (best bid/ask files):** 300,000 updates from a day of Binance futures
  `bookTicker` data became 608,292 level events. The engine's best prices and sizes match the
  values computed straight from the CSV on every update, with zero rejected events and zero
  fills (so the event ordering never crossed the book). The sanitized build gives byte-identical
  output.
- **Independent real-data check:** 45 seconds of live Binance.US BTCUSDT depth and trades were
  recorded, converted at the native 0.01 tick, and replayed. The final best bid and best ask
  (price and size) equal those from a separate minimal Python reconstruction.

## 9. Measured (not final: first numbers on this machine)

AMD Ryzen 5 5600H, GCC 13.3 `-O3 -march=native`, WSL2, thread pinned, 3 repeats merged,
first 10% warm-up, timing overhead subtracted, resolution about 10 ns.

Synthetic order-level stream, 2,000,000 events (787,539 fills):

```
stage       mean     p50     p90     p99    p99.9
apply       65 ns    30 ns  120 ns  341 ns   620 ns
total       99 ns    60 ns  161 ns  370 ns   692 ns       about 21 million events/s untimed
```

Synthetic level-2 stream, 2,000,000 events: total p50 50 ns, p99 100 ns, p99.9 241 ns, about
26 million events/s.

Real recording (1,028 events at 0.1 tick, replayed 200 times, warm cache): total p50 61 ns,
p99 224 ns, p99.9 655 ns.

Caveats: worst-case values (hundreds of microseconds to over a millisecond) are the virtual
machine or operating system pausing the thread, not the code. A 45-second recording tests the
plumbing; it is not research data. These are internal call times, not exchange tick-to-trade.
