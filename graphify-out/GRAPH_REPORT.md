# Graph Report - quantc++  (2026-12-19)

## Corpus Check
- 11 files · ~9,714 words
- Verdict: corpus is large enough that graph structure adds value.
- Unclassified: 4 file(s) not represented in the graph (top: (none) 4)

## Summary
- 257 nodes · 554 edges · 9 communities
- Extraction: 94% EXTRACTED · 6% INFERRED · 0% AMBIGUOUS · INFERRED: 34 edges (avg confidence: 0.85)
- Token cost: 0 input · 0 output

## Graph Freshness
- Built from commit: `1d6cbb65`
- Run `git rev-parse HEAD` and compare to check if the graph is stale.
- Run `graphify update .` after code changes (no API cost).

## Community Hubs (Navigation)
- bench_book.cpp
- OrderBook
- OrderId
- ReferenceBook
- order_book.cpp
- Order
- test_book.cpp
- IdIndex
- BookConfig

## God Nodes (most connected - your core abstractions)
1. `OrderBook` - 55 edges
2. `ReferenceBook` - 32 edges
3. `Price` - 26 edges
4. `OrderId` - 26 edges
5. `Side` - 19 edges
6. `Status` - 18 edges
7. `Qty` - 17 edges
8. `check_valid()` - 17 edges
9. `Trade` - 15 edges
10. `OrderBook::match()` - 15 edges

## Surprising Connections (you probably didn't know these)
- `test_slots_are_reused()` --references--> `OrderBook`  [INFERRED]
  concepts/01-order-book/tests/test_book.cpp → concepts/01-order-book/include/lobstar/order_book.hpp
- `test_wide_book_bitmap()` --references--> `OrderBook`  [INFERRED]
  concepts/01-order-book/tests/test_book.cpp → concepts/01-order-book/include/lobstar/order_book.hpp
- `OrderBook::match()` --calls--> `opposite()`  [INFERRED]
  concepts/01-order-book/src/order_book.cpp → concepts/01-order-book/include/lobstar/types.hpp
- `Op` --references--> `OrderId`  [EXTRACTED]
  concepts/01-order-book/bench/bench_book.cpp → concepts/01-order-book/include/lobstar/types.hpp
- `Op` --references--> `Price`  [EXTRACTED]
  concepts/01-order-book/bench/bench_book.cpp → concepts/01-order-book/include/lobstar/types.hpp

## Import Cycles
- None detected.

## Communities (9 total, 0 thin omitted)

### Community 0 - "bench_book.cpp"
Cohesion: 0.06
Nodes (22): apply(), cpu_model(), cycles(), cycles_per_ns(), Kind, AddCross, AddRest, Cancel (+14 more)

### Community 1 - "OrderBook"
Cohesion: 0.06
Nodes (23): OrderBook, asks_, bids_, BookSide, bm, levels, cfg_, index_ (+15 more)

### Community 2 - "OrderId"
Cohesion: 0.13
Nodes (23): opposite(), OrderId, Price, Qty, Side, Buy, Sell, Status (+15 more)

### Community 3 - "ReferenceBook"
Cohesion: 0.08
Nodes (15): Trade, aggressor_id, aggressor_side, price, qty, resting_id, ReferenceBook, asks_ (+7 more)

### Community 4 - "order_book.cpp"
Cohesion: 0.16
Nodes (10): LevelBitmap, kNone, levels_, OrderBook::best_ask(), OrderBook::best_bid(), OrderBook::in_range(), OrderBook::link_back(), OrderBook::match() (+2 more)

### Community 5 - "Order"
Cohesion: 0.13
Nodes (11): Order, id, next, prev, price, qty, side, OrderPool (+3 more)

### Community 6 - "test_book.cpp"
Cohesion: 0.18
Nodes (16): check_valid(), test_cancel(), test_crossing_order_fills_at_resting_price(), test_empty_book(), test_market_order_sweeps_levels_and_discards_remainder(), test_modify_increase_loses_priority(), test_modify_price_can_match(), test_modify_reduce_keeps_priority() (+8 more)

### Community 7 - "IdIndex"
Cohesion: 0.20
Nodes (7): IdIndex, entries_, Entry, key, slot, mask_, shift_

### Community 8 - "BookConfig"
Cohesion: 0.25
Nodes (6): BookConfig, max_orders, min_price, num_levels, OrderBook::OrderBook(), cfg()

## Knowledge Gaps
- **67 isolated node(s):** `AddRest`, `AddCross`, `Cancel`, `Market`, `kind` (+62 more)
  These have ≤1 connection - possible missing edges. (Counts symbols only; 107 node(s) total have ≤1 connection when file, concept and rationale nodes are included.)

## Suggested Questions
_Questions this graph is uniquely positioned to answer:_

- **Why does `OrderBook` connect `OrderBook` to `bench_book.cpp`, `OrderId`, `ReferenceBook`, `order_book.cpp`, `Order`, `test_book.cpp`, `IdIndex`, `BookConfig`?**
  _High betweenness centrality (0.401) - this node is a cross-community bridge._
- **Are the 2 inferred relationships involving `OrderBook` (e.g. with `test_slots_are_reused()` and `test_wide_book_bitmap()`) actually correct?**
  _`OrderBook` has 2 INFERRED edges - model-reasoned connections that need verification._
- **What connects `AddRest`, `AddCross`, `Cancel` to the rest of the system?**
  _67 weakly-connected nodes found - possible missing edges._
- **Should `bench_book.cpp` be split into smaller, more focused modules?**
  _Cohesion score 0.05844155844155844 - nodes in this community are weakly interconnected._
- **Why does `ReferenceBook` connect `ReferenceBook` to `bench_book.cpp`, `BookConfig`, `OrderId`?**
  _High betweenness centrality (0.129) - this node is a cross-community bridge._
- **Should `OrderBook` be split into smaller, more focused modules?**
  _Cohesion score 0.05975609756097561 - nodes in this community are weakly interconnected._
- **Why does `Price` connect `OrderId` to `bench_book.cpp`, `OrderBook`, `ReferenceBook`, `order_book.cpp`, `Order`, `BookConfig`?**
  _High betweenness centrality (0.101) - this node is a cross-community bridge._