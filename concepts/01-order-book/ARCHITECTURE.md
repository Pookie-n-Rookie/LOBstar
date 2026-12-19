# 01 Order Book: Architecture

[← System overview](../../docs/ARCHITECTURE.md)

**Job:** hold every resting order, match incoming orders by price-time priority, and
answer "what is the best bid and ask?" in a few nanoseconds, with no heap allocation
after startup.

**In plain words:** the order book is the list of everyone waiting to buy or sell at each price. This is the fast data structure that keeps that list, matches a new order against it, and answers "what is the best price right now?" in a few nanoseconds. A deliberately simple second version is used to check it is right.

Status: **implemented and tested** (unit tests, differential fuzzing, sanitizers, first benchmark).
Version one limits: fixed price window (out-of-window prices are rejected), single product,
single thread, limit and market orders only.

## 1. Components

```mermaid
flowchart TB
    API[OrderBook API<br/>add / cancel / modify / market]
    ENG[Matching engine<br/>price-time priority]
    LAD[Price ladder<br/>one per side]
    BMP[Occupancy bitmap<br/>finds best price fast]
    LVL[Level queue<br/>intrusive FIFO list]
    POOL[Order pool<br/>preallocated, free list]
    IDX[Order ID index<br/>id to pool slot]
    EVT[Event output<br/>trades and book updates]
    REF[Reference book<br/>std::map, tests only]

    API --> ENG
    ENG --> LAD
    LAD --> BMP
    LAD --> LVL
    LVL --> POOL
    ENG --> IDX
    IDX --> POOL
    ENG --> EVT
    REF -. same input, compare output .-> API
```

## 2. Core data structures

| Piece | Design | Why |
|---|---|---|
| Price | integer ticks, never floating point | exact comparison, array index |
| Ladder | array of levels, `index = (price - base) / tick` | O(1) access, no tree walk |
| Level | head and tail pointers of a FIFO list, plus total quantity | oldest order first, O(1) append |
| Orders | fixed-size struct in a preallocated pool, linked by slot index | no `new`, cache-friendly, 32-bit links |
| Best price | bitmap of non-empty levels, find first set bit | best bid/ask without scanning |
| ID lookup | open-addressing table or direct array keyed by order id | O(1) cancel and modify |

The ladder is a fixed window `[min_price, min_price + num_levels)`. Orders outside it
return `PriceOutOfRange`. Re-centring the window as the market drifts is later work.

The bitmap has one bit per level, plus summary tiers above it (64 bits per word), so the
best bid (highest set bit) and best ask (lowest set bit) cost one instruction per tier.

## 3. Flow: adding a limit order

```mermaid
flowchart TB
    A[New limit order<br/>side, price, qty, id] --> B{Crosses the<br/>opposite best price?}
    B -- no --> C[Take a slot from the pool]
    C --> D[Append to FIFO at price level]
    D --> E[Set bitmap bit if level was empty]
    E --> F[Record id in index]
    F --> G[Emit book update]
    B -- yes --> H[Match against oldest order<br/>at best opposite level]
    H --> I[Emit trade]
    I --> J{Order fully filled?}
    J -- yes --> K[Done]
    J -- no --> L{Level empty?}
    L -- yes --> M[Clear bit, move to next best level]
    M --> B
    L -- no --> H
```

Cancel and modify go through the ID index straight to the order, unlink it from its
FIFO, and clear the bitmap bit if the level became empty. A modify that raises quantity
or changes price loses queue priority; a pure quantity decrease keeps it.

## 4. Invariants (checked in tests)

- After every operation the book is not crossed: best bid is below best ask.
- A level's stored total equals the sum of its orders.
- Within a level, orders are in arrival order.
- An id is in the index if and only if the order is resting.
- Pool slots in use plus free slots equals pool capacity.

## 5. Correctness testing

```mermaid
flowchart LR
    OPS[Random operation stream<br/>seeded] --> FAST[Fast book]
    OPS --> REFB[Reference book]
    FAST --> CMP{Same trades,<br/>same book state?}
    REFB --> CMP
    CMP -- yes --> PASS[Next operation]
    CMP -- no --> FAIL[Stop, print seed<br/>and operation index]
```

Also: unit tests for each rule above, run under ASan and UBSan.

## 6. Files

```
include/lobstar/types.hpp          Price, Qty, OrderId, Side, Status, Trade, BookConfig
include/lobstar/level_bitmap.hpp   multi-tier occupancy bitmap
include/lobstar/order_pool.hpp     32-byte Order, preallocated pool with free list
include/lobstar/id_index.hpp       id to slot hash table (linear probing, backward-shift delete)
include/lobstar/order_book.hpp     public interface
src/order_book.cpp                 matching, rest, cancel, modify, validate
tests/reference_book.hpp           std::map oracle
tests/test_book.cpp                15 rule tests
tests/fuzz_book.cpp                differential fuzzer (seed and op count as arguments)
bench/bench_book.cpp               latency percentiles per operation type
```

## 7. Verification done

- 15 unit tests, one per market rule.
- Differential fuzz: 5 seeds x 300,000 operations in CTest, plus longer runs
  (1,000,000 operations release, 2,000,000 under ASan and UBSan). Fast book and
  reference agree on status, trades, best prices, and full book state.
- Mutation check: five deliberately broken versions of the book were each caught by
  the fuzzer (one of them was missed by the unit tests, which is why
  `modify_same_qty_keeps_priority` was added).
- Builds and passes with GCC 13.3 and Clang 18.1, and under ASan and UBSan.
  clang-tidy bugprone and performance checks report nothing in `src/`.

## 8. Measured (first benchmark)

AMD Ryzen 5 5600H, GCC 13.3, `-O3 -march=native`, WSL2, 2,000,000 operations (first
200,000 are warm-up), book depth stays at tens of orders, timing overhead (about 20 ns)
subtracted, timing granularity about 10 ns:

```
operation        p50     p90     p99     p99.9
add (rests)      30 ns   39 ns   150 ns  430 ns
add (matches)    39 ns   79 ns   180 ns  450 ns
cancel           20 ns   30 ns   39 ns   110 ns
market           39 ns   69 ns   108 ns  200 ns
throughput       about 40 million operations per second (untimed pass)
```

Caveats: warm cache and a shallow book flatter these numbers. Worst-case values (tens
of microseconds) mostly come from the virtual machine and the operating system. These are
internal call times, not exchange tick-to-trade. Deeper books and cold-cache runs come
with the replay work in concept 02.
