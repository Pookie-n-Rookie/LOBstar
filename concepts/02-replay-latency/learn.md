# Learn: Replay and Latency Measurement

Each section goes one level deeper. Stop whenever you have what you need.

- Level 1: why we replay, in plain words
- Level 2: what the data looks like (level 1, 2 and 3 feeds)
- Level 3: the event file, and why it is built the way it is
- Level 4: measuring time on a CPU
- Level 5: histograms, percentiles, and why averages lie
- Level 6: the real-data pipeline and its honest limits
- Quiz at the end, with answers

---

## Level 1: Why replay?

Imagine you build a self-driving car. You cannot test it by waiting for real traffic to
happen the way you want. Instead you **record** real drives and **replay** them to your
software as many times as you like, changing the software each time.

Trading systems work the same way. A **replay** feeds recorded market events into your
code in the original order. That gives you three things:

1. **Repeatability.** The same input produces the same output, every run. If a number
   changes, your code changed it, not the market.
2. **Honest testing.** Real markets are messier than anything you would invent.
3. **Measurement.** You can time exactly the same work over and over, and compare versions.

```mermaid
flowchart LR
    R[(Recorded events<br/>file)] --> P[Replayer]
    P --> B[Order book]
    B --> M[Metrics]
    P -.-> M
```

The key rule is **determinism**: same file in, same results out. We prove it by computing
a checksum over every trade and checking it is identical on every run.

---

## Level 2: What does market data look like?

Exchanges publish data at three levels of detail. Think of a stadium crowd:

| Level | What you see | Stadium analogy |
|---|---|---|
| **Level 1** | Only the best bid and ask | "The front row's prices" |
| **Level 2** | Total size at each price | "How many people stand at each price" |
| **Level 3** | Every individual order | "Every person, in line order, with a name tag" |

Our order book from concept 01 is **level 3**: it tracks individual orders, because queue
position matters for trading. But most public feeds, including the free Binance feed we
record, are only **level 2**: they say "price 47,185.50 now has 0.74 BTC", with no orders.

### Bridging level 2 to level 3

The **level adapter** (`level_adapter.hpp`) keeps exactly **one synthetic order per price
level**:

```mermaid
flowchart TB
    U[Update: price P now has total Q] --> Z{Q is 0?}
    Z -- yes --> C[cancel the synthetic order at P]
    Z -- no --> E{level exists?}
    E -- no --> X[remove asks the feed has implicitly deleted<br/>then add a synthetic order of size Q]
    E -- yes --> M[modify the order to size Q]
```

Why the "remove crossed levels" step? A real feed never shows a crossed book (best bid
at or above best ask). But two updates can arrive in either order, so for an instant our
book might see a new bid at 101 while an ask at 100 has not been deleted yet. Without the
clean-up, the book would treat that as a trade. The adapter removes the stale ask first.

**Honest limitation:** we cannot know the real queue behind a level, so on level-2 data
any result that depends on *where you stand in the queue* is an approximation.

---

## Level 3: The event file

### Fixed-size records instead of text

A common format is JSON text:
`{"type":"add","id":1,"side":"sell","price":150,"qty":10}`. Reading it means scanning
characters, parsing numbers, and allocating strings. That costs hundreds of nanoseconds
and the cost varies.

Our file is **binary with fixed-size records**: every event is exactly 32 bytes.

```
offset  size  field
0       8     ts_ns   time the event was received, nanoseconds
8       8     id      order id
16      4     price   in ticks (whole-number price steps)
20      4     qty     in lots (whole-number quantity steps)
24      1     type    1 Add, 2 Cancel, 3 Modify, 4 Market, 5 LevelSet, 6 Trade
25      1     side    0 buy, 1 sell
26      6     padding zeros
```

A worked example: "at time 1000 ns, order 1 sells 10 at price 150" is these 32 bytes
(hexadecimal, little-endian, so the low byte comes first):

```
E8 03 00 00 00 00 00 00   ts_ns = 0x03E8 = 1000
01 00 00 00 00 00 00 00   id    = 1
96 00 00 00               price = 0x96 = 150
0A 00 00 00               qty   = 10
01                        type  = Add
01                        side  = sell
00 00 00 00 00 00         padding
```

Because every record has the same size and layout, "parsing" is just **treating the bytes
as a struct**. Event number `i` lives at byte `64 + 32 * i`. No scanning, no allocation.

### Memory mapping

Instead of reading the file into a buffer, we ask the operating system to **map** it into
our address space. The file then looks like an ordinary array in memory, and the OS loads
pages on demand. We pass a flag (`MAP_POPULATE`) that loads every page up front. Why?
A **page fault** in the middle of the replay (the OS fetching a page from disk) can cost
tens of microseconds and would show up as a fake latency spike.

### The header and defensive checks

The first 64 bytes hold a magic string, a version, the record size, the event count, and
the price window the book needs. When opening a file we check all of them and also check
that the file size equals exactly `64 + count * 32`. A file cut short by a crash is
rejected instead of silently replaying half the data. The tests damage files on purpose
(truncate, pad, wrong magic, wrong version) and require rejection.

### The replay clock

During replay, "time" means **the timestamp stored in the event**, not the computer's
clock. That is what makes results independent of how fast your machine is.

Two modes:
- **Fast:** go as quickly as possible. Used for benchmarks and tests.
- **Scaled:** wait so events arrive with the recorded gaps divided by a speed factor.
  `--speed 5` replays five times faster than real life. Good for a demo recording.

Scaled mode sleeps for long waits and spins for the last two milliseconds, because on
WSL the sleep timer can overshoot by milliseconds. Measured worst lateness: about 66
microseconds.

---

## Level 4: Measuring time on a CPU

### Why not just use the clock?

`std::chrono::steady_clock::now()` is accurate to nanoseconds, but calling it costs tens
of nanoseconds itself, which is as long as the thing we want to time. Instead we read the
CPU's own cycle counter.

### The timestamp counter (TSC)

Every modern x86 CPU has a counter that ticks at a constant rate (on this machine about
3.3 billion times a second). Reading it is one instruction, `rdtsc`. Subtracting two
readings gives elapsed ticks, and dividing by the tick rate gives nanoseconds.

- **Calibration:** measure how many ticks pass in 250 ms of real time, then
  `ticks_per_ns = ticks / ns`. Ours is about 3.3.
- **Invariant TSC:** older CPUs changed the rate when the CPU sped up or down, which ruined
  timing. Modern ones keep it constant. Linux reports this as `constant_tsc` and
  `nonstop_tsc`, and the tool prints whether both are present.

### The kitchen problem: out-of-order execution

A CPU does not run your instructions strictly in order. It is like a kitchen cooking
several dishes at once: a dish you ordered later can finish first. If you ask for the
time "after the dish", the clock reading itself might happen before the dish is done.

The fix is a **fence**. `lfence` means "finish everything started so far before going
on". We put one before and after each `rdtsc`. Now the reading means exactly "the work
above is complete".

### Overhead and resolution

- Reading the counter with fences costs about **66 cycles (about 20 ns)**. We measure it
  (median of many back-to-back reads) and **subtract** it from every stage.
- Our readings come in steps of about **10 ns**, not 1 ns, because of how this virtual
  machine exposes the counter. So a stage that shows "0.0" means "shorter than we can
  resolve", not "free".
- We **discard the first 10% of events** (warm-up), when caches and branch predictors are
  still learning.
- We **pin the thread to one core** so the operating system does not move it mid-run.

---

## Level 5: Histograms, percentiles, and why averages lie

Suppose you time 1,000 operations. 999 take 30 ns. One takes 50,000 ns.

- The **average** is about 80 ns. It looks fine.
- The **maximum** is 50,000 ns.

In trading, that one slow operation may be the one that costs money, and it hides inside
the average. So we report **percentiles**:

- **p50** (median): half the operations were faster than this.
- **p99**: 99 out of 100 were faster than this.
- **p99.9**: 999 out of 1000 were faster than this. The tail.
- **max**: the worst one seen.

### Storing millions of timings in a fixed amount of memory

Keeping every sample would use gigabytes and sorting would be slow. A **histogram**
counts how many samples fall in each bucket instead. Our histogram is **log-linear**:

```
value range      bucket width
0 .. 255         1      (every value has its own bucket: exact)
256 .. 511       2
512 .. 1023      4
1024 .. 2047     8
...              doubles each time, so the relative error stays under 1/128
```

Every power-of-two range is split into 128 equal buckets, so any value is stored to
within about 0.8%, and the whole histogram is a fixed 7,424 counters (58 KB) whether you
record a thousand samples or a billion. Recording a sample is a few instructions.

**Worked example.** Value 1000:
- The highest set bit is bit 9 (512 <= 1000 < 1024), so `shift = 9 - 7 = 2`.
- `index = (shift + 1) * 128 + ((1000 >> 2) - 128) = 384 + 122 = 506`.
- Bucket 506 covers 1000 to 1003 (width 4).

Value 5000 lands in bucket 796, covering 4992 to 5023 (width 32, which is 0.6% of 5000).

A percentile is found by walking the buckets, adding up counts until the running total
reaches the wanted rank, then reporting that bucket's top value (never lower than the true
answer, and at most 0.8% higher). p100 is exact because we track the true maximum.

The tests compare our percentiles against a fully sorted array of 300,000 random values
spanning nine orders of magnitude. They never under-report and never over-report by more
than 0.8%.

### Reading the real result table

From `replay_tool` on 2,000,000 generated order-level events (AMD Ryzen 5 5600H, WSL2,
GCC 13.3, thread pinned, 3 repeats merged, nanoseconds):

```
stage       mean    p50     p90     p99     p99.9      max
decode       0.8    0.0     0.0    10.0      89.9   153104
apply       65.1   30.0   120.2   341.1     619.6  1349802
touch       25.8   20.0    30.0    30.0      49.9   577303
features     7.8   10.0    10.0    10.0      30.0   888662
total       99.4   59.9   160.7   370.2     692.2  1350282
```

How to read it:
- **decode** is below our resolution for most events. It is a few instructions.
- **apply** is the real work. Its median is 30 ns but p90 is 120 ns: orders that match
  and walk the book cost more than ones that just rest.
- **max is about a millisecond but p99.9 is under 700 ns.** The huge maximum is not our
  code. It is the virtual machine or the operating system pausing the thread (an
  interrupt, a timer, another process). Those pauses are rare, and p99.9 shows the code
  itself. This is why you must look at several percentiles and know what the max means.
- **Throughput** with no timing code at all: about 21 million events per second.

A subtle trap, called **coordinated omission**: if the system stalls and you only time
the operations that actually ran, you never record the operations that *should* have
arrived during the stall. Real latency is worse than measured. Our replay is
closed-loop (it waits for each event to finish), so it measures service time, not the
delay a live feed would add during a stall. We say so rather than hide it.

---

## Level 6: The real-data pipeline

### Recording

`scripts/record_feed.py` connects to the exchange's public websocket (no account, no
key, no money) and saves every message with the local receive time. It also fetches one
full **snapshot** of the book.

### Synchronising updates with the snapshot

The websocket sends *changes* ("price P now has Q"). A change only makes sense relative
to a starting book, which is the snapshot. Each change carries two numbers, `U` (first
update id) and `u` (last update id). The exchange's documented rules, which
`convert_feed.py` implements:

```mermaid
flowchart TB
    S[Snapshot with lastUpdateId = L] --> D{Next update}
    D -- "u <= L" --> SK[Skip: the snapshot already contains it]
    D -- "first kept update" --> CK{"U <= L+1 <= u ?"}
    CK -- no --> ERR[Cannot synchronise: record again]
    CK -- yes --> AP[Apply]
    D -- "later update" --> CT{"U == previous u + 1 ?"}
    CT -- yes --> AP
    CT -- no --> GAP[Gap: stop, nothing after is trusted]
```

A worked example with `L = 100`:
- update (U=90, u=99): u <= 100, skipped.
- update (U=100, u=101): 100 <= 101 <= 101, kept as the first.
- update (U=102, u=103): U equals 101 + 1, kept.
- update (U=105, u=106): U should have been 104. **Gap.** We stop, and everything after is
  ignored, because applying a change to the wrong book would corrupt it.

### Tick and lot sizes

The exchange's own tick is 0.01. We can merge prices into coarser buckets (default 0.1)
to keep the price range inside a smaller window. When merging, **bids round down and asks
round up**. That guarantees the best bid's bucket is always strictly below the best ask's
bucket. If both rounded the same way, the rounding alone could make the book look crossed.

### How we know it is right on real data

We recorded 45 seconds of live Binance.US data and converted it at the exchange's native
tick (no merging). A completely separate, minimal Python program that shares no code with
the converter reconstructed the final book. The C++ book ended with the same best bid
(price and size) and the same best ask (price and size). That is an independent check on
the whole path from websocket to order book.

### Honest limits

- **Local receive time**, not exchange time, drives the replay clock. It includes network
  delay and jitter.
- **Only prices inside the window are kept.** The snapshot goes 1,000 levels deep, much
  farther than the window, so most far-away levels are dropped. They do not affect the
  touch, but they do affect "depth" statistics.
- **One short recording is a test of the plumbing, not research data.** Concept 03 needs
  hours or days of data.
- **Level-2 data hides queue positions** (see Level 2).
- **Latency numbers are internal** (one machine, one thread, warm cache), not exchange
  tick-to-trade.

---

## Level 7: Two threads and the memory-ordering rules

### The plain version
Two people share a whiteboard. One writes numbers, the other reads them. If the reader looks while the writer is
halfway through, they see garbage. The usual fix is a lock: only one person at the board at a time. Locks are safe
but slow, because someone waits. A **lock-free queue** is a whiteboard arranged so that the writer and the reader
never need to wait for each other, as long as there is exactly one of each.

### How the ring works
A fixed array of slots is used as a circle. The writer owns a `tail` counter (where the next item goes) and the
reader owns a `head` counter (where the next item comes from). Both counters only ever count up; the slot is the
counter modulo the size (the size is a power of two so this is a cheap bit mask). The queue is empty when head
equals tail, and full when tail minus head equals the size.

### Why plain variables are not enough
Compilers and CPUs reorder memory operations to go faster. Without a rule, the reader could see the new `tail`
*before* it can see the item the writer put in the slot, and read stale data. An **atomic** variable with
`release` on the writer's store and `acquire` on the reader's load creates a one-way guarantee: everything the
writer did before the release is visible to the reader after the acquire. That single pairing is the whole
correctness argument, and it is why the code comments say which side each ordering protects.

### Two speed tricks
- **Separate cache lines.** `head` and `tail` are placed 64 bytes apart. If they shared a cache line, each core
  writing its own counter would keep invalidating the other's copy (false sharing) and both would crawl.
- **Cached remote index.** The writer keeps a copy of the last `head` it saw and only re-reads the real one when
  the queue looks full. That removes most cross-core traffic.

### How I checked it
ThreadSanitizer watches every memory access and reports data races. I ran the two-thread stress test under it, and I
also deliberately weakened each of the four orderings to `relaxed`; the sanitizer caught all four, which shows the
check can fail and is not just passing by default. The pipeline result (trade checksum, trade count, final best bid
and ask) is identical to the single-thread replay.

### The honest result
The queue is about 4 times the throughput of a mutex queue in a micro-benchmark. But the two-thread replay is not
faster than one thread, because the book thread does nearly all the work. The value of the split is decoupling (a
slow consumer cannot slow the producer) and exactness, not speed.

## Quiz

Try before opening the answers.

1. Why does the event file use fixed-size records instead of JSON text?
2. What is the difference between the replay clock and the wall clock, and why does the engine use the first?
3. What does `lfence` do around `rdtsc`, and what goes wrong without it?
4. Which histogram bucket holds the value 1000, and what range does it cover?
5. Why is the histogram's memory use fixed no matter how many samples are recorded?
6. A run shows p50 = 30 ns, p99.9 = 600 ns, max = 1,300,000 ns. What would you conclude, and what would you check next?
7. The `decode` row shows 0.0 ns at p50. Does decode cost nothing?
8. Snapshot `lastUpdateId` is 100. Updates arrive as (U=95, u=100), (U=99, u=102), (U=103, u=104), (U=108, u=109). Which are applied?
9. Why do bids round down and asks round up when merging price levels?
10. Why does the adapter remove stale asks before adding a bid that would cross them?
11. (Harder) Our replay waits for each event to finish before starting the next. How could that hide real latency, and what is this effect called?
12. (Harder) Why does the tool replay small files many times before reporting throughput?

<details>
<summary>Answers</summary>

1. Fixed-size binary records need no scanning or allocation: event `i` is at byte `64 + 32*i`, so reading is a cast. JSON must be parsed character by character, which is slow and variable.
2. The replay clock is the timestamp stored in the event, the wall clock is the computer's real time. Using event time makes results the same on any machine at any speed, which is what determinism needs.
3. It forces all earlier instructions to finish before the counter is read (and later ones not to start early). Without it, out-of-order execution can read the counter before the work you wanted to time has completed, so the measurement is too small and varies.
4. Bucket 506, covering 1000 to 1003.
5. Counts are kept per bucket, not per sample, and the number of buckets is fixed (7,424).
6. The typical case and the rare slow case are fine; the max is a rare pause, most likely the VM or OS interrupting the thread rather than the code. Check the p99.99, whether it reproduces at the same place on repeat runs (code would; random interrupts would not), and whether pinning or a quieter machine removes it.
7. No. It is below the timer's resolution of about 10 ns after subtracting the measurement overhead. It means "too small to resolve".
8. (U=95, u=100) is skipped because u <= 100. (U=99, u=102) is applied because 99 <= 101 <= 102. (U=103, u=104) is applied because 103 = 102 + 1. (U=108, u=109) is a gap (it should start at 105), so we stop there.
9. So the best bid bucket is always strictly less than the best ask bucket. If both rounded the same direction, two different prices could land in one bucket and the book would look crossed.
10. A real feed never shows a crossed book. The asks are already deleted on the exchange, we just have not processed that update yet. Removing them avoids the book generating false trades.
11. If the system stalls for a long time, a real feed keeps sending events during the stall. Those events would wait and experience extra delay. A closed-loop replay never creates that backlog, so it understates the delay seen by queued events. This is coordinated omission.
12. A file with a thousand events finishes in microseconds, so one pass is too short to time reliably. Repeating until several million events have run gives a rate that means something.

</details>

---

## Code map

| Idea | File |
|---|---|
| Event record and file header | `include/lobstar/events.hpp` |
| Open, validate, map, write files | `include/lobstar/event_file.hpp`, `src/event_file.cpp` |
| Cycle counter, calibration, overhead, pinning | `include/lobstar/timing.hpp`, `src/timing.cpp` |
| Log-linear histogram | `include/lobstar/histogram.hpp` |
| Level-2 to order-level adapter | `include/lobstar/level_adapter.hpp` |
| Mid, imbalance, microprice | `include/lobstar/features.hpp` |
| The replay loop and stage timing | `include/lobstar/replay.hpp` |
| Synthetic data | `include/lobstar/event_gen.hpp`, `src/event_gen.cpp` |
| Command line tools | `tools/gen_events.cpp`, `tools/replay_tool.cpp` |
| Record a live feed | `scripts/record_feed.py` |
| Convert a recording | `scripts/convert_feed.py` |
| Tests | `tests/test_events.cpp`, `test_histogram.cpp`, `test_replay.cpp`, `test_convert_feed.py` |
