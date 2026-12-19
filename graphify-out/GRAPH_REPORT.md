# Graph Report - quantc++  (2026-12-19)

## Corpus Check
- 30 files · ~21,012 words
- Verdict: corpus is large enough that graph structure adds value.
- Unclassified: 4 file(s) not represented in the graph (top: (none) 4)

## Summary
- 539 nodes · 1167 edges · 19 communities
- Extraction: 90% EXTRACTED · 10% INFERRED · 0% AMBIGUOUS · INFERRED: 112 edges (avg confidence: 0.85)
- Token cost: 0 input · 0 output

## Graph Freshness
- Built from commit: `b6e333bc`
- Run `git rev-parse HEAD` and compare to check if the graph is stale.
- Run `graphify update .` after code changes (no API cost).

## Community Hubs (Navigation)
- order_book.hpp
- OrderBook
- OrderId
- ReferenceBook
- replay
- Order
- test_book.cpp
- bench_book.cpp
- test_events.cpp
- Histogram
- convert_feed.py
- test_convert_feed.py
- TopOfBook
- FileHeader
- generate_l3
- test_replay.cpp
- Event
- EventType
- GeneratedStream

## God Nodes (most connected - your core abstractions)
1. `OrderBook` - 66 edges
2. `Price` - 38 edges
3. `ReferenceBook` - 33 edges
4. `OrderId` - 31 edges
5. `replay()` - 25 edges
6. `Side` - 25 edges
7. `Histogram` - 23 edges
8. `Event` - 22 edges
9. `Qty` - 22 edges
10. `FileHeader` - 20 edges

## Surprising Connections (you probably didn't know these)
- `test_slots_are_reused()` --references--> `OrderBook`  [INFERRED]
  concepts/01-order-book/tests/test_book.cpp → concepts/01-order-book/include/lobstar/order_book.hpp
- `test_wide_book_bitmap()` --references--> `OrderBook`  [INFERRED]
  concepts/01-order-book/tests/test_book.cpp → concepts/01-order-book/include/lobstar/order_book.hpp
- `generate_l3()` --references--> `OrderBook`  [INFERRED]
  concepts/02-replay-latency/src/event_gen.cpp → concepts/01-order-book/include/lobstar/order_book.hpp
- `test_hook_sees_every_event_and_book_state()` --references--> `OrderBook`  [INFERRED]
  concepts/02-replay-latency/tests/test_replay.cpp → concepts/01-order-book/include/lobstar/order_book.hpp
- `test_replay_matches_reference_book()` --calls--> `book_config_of()`  [INFERRED]
  concepts/02-replay-latency/tests/test_replay.cpp → concepts/02-replay-latency/include/lobstar/events.hpp

## Import Cycles
- None detected.

## Communities (19 total, 0 thin omitted)

### Community 0 - "order_book.hpp"
Cohesion: 0.10
Nodes (3): die(), main(), status_name()

### Community 1 - "OrderBook"
Cohesion: 0.05
Nodes (39): LevelBitmap, kNone, levels_, OrderBook, asks_, bids_, BookSide, bm (+31 more)

### Community 2 - "OrderId"
Cohesion: 0.08
Nodes (27): IdIndex, entries_, Entry, key, slot, mask_, shift_, OrderView (+19 more)

### Community 3 - "ReferenceBook"
Cohesion: 0.06
Nodes (21): BookConfig, max_orders, min_price, num_levels, Trade, aggressor_id, aggressor_side, price (+13 more)

### Community 4 - "replay"
Cohesion: 0.06
Nodes (43): apply(), ClockMode, Fast, Scaled, decode(), Decoded, id, op (+35 more)

### Community 5 - "Order"
Cohesion: 0.14
Nodes (10): Order, id, next, prev, price, qty, side, OrderPool (+2 more)

### Community 6 - "test_book.cpp"
Cohesion: 0.21
Nodes (16): check_valid(), test_cancel(), test_crossing_order_fills_at_resting_price(), test_empty_book(), test_market_order_sweeps_levels_and_discards_remainder(), test_modify_increase_loses_priority(), test_modify_price_can_match(), test_modify_reduce_keeps_priority() (+8 more)

### Community 7 - "bench_book.cpp"
Cohesion: 0.07
Nodes (24): apply(), cpu_model(), cycles(), cycles_per_ns(), Kind, AddCross, AddRest, Cancel (+16 more)

### Community 8 - "test_events.cpp"
Cohesion: 0.08
Nodes (14): EventFile, base_, size_, EventFile::open(), EventFile::operator=(), EventFile::timestamps_sorted(), set_err(), write_event_file() (+6 more)

### Community 9 - "Histogram"
Cohesion: 0.14
Nodes (17): read_top(), Histogram, counts_, kBuckets, kSub, kSubBits, sum_, total_ (+9 more)

### Community 10 - "convert_feed.py"
Cohesion: 0.12
Nodes (11): Book, convert(), emit(), emit_level(), in_window(), ConvertError, load(), main() (+3 more)

### Community 11 - "test_convert_feed.py"
Cohesion: 0.20
Nodes (6): agg_trade(), ConvertTests, depth(), read_lobev(), snapshot(), write_jsonl()

### Community 12 - "TopOfBook"
Cohesion: 0.13
Nodes (14): compute_features(), Features, imbalance, microprice, mid, TopOfBook, ask, ask_qty (+6 more)

### Community 13 - "FileHeader"
Cohesion: 0.14
Nodes (12): FileHeader, event_count, event_size, magic, max_orders, min_price, num_levels, qty_unit (+4 more)

### Community 14 - "generate_l3"
Cohesion: 0.29
Nodes (9): book_config_of(), generate_l2(), generate_l3(), make_event(), make_header(), test_generators_are_deterministic(), test_hook_sees_every_event_and_book_state(), test_level2_replay_reproduces_the_feed_state() (+1 more)

### Community 15 - "test_replay.cpp"
Cohesion: 0.24
Nodes (7): apply_to_reference(), ev(), test_adapter_basic(), test_adapter_never_trades_on_crossing_update(), test_hand_built_stream(), test_replay_matches_reference_book(), test_scaled_mode_waits()

### Community 16 - "Event"
Cohesion: 0.20
Nodes (8): Event, id, pad, price, qty, side, ts_ns, type

### Community 17 - "EventType"
Cohesion: 0.29
Nodes (7): EventType, Add, Cancel, LevelSet, Market, Modify, Trade

### Community 18 - "GeneratedStream"
Cohesion: 0.50
Nodes (3): GeneratedStream, events, header

## Knowledge Gaps
- **143 isolated node(s):** `id`, `qty`, `side`, `price`, `total` (+138 more)
  These have ≤1 connection - possible missing edges. (Counts symbols only; 227 node(s) total have ≤1 connection when file, concept and rationale nodes are included.)

## Suggested Questions
_Questions this graph is uniquely positioned to answer:_

- **Why does `OrderBook` connect `OrderBook` to `order_book.hpp`, `OrderId`, `ReferenceBook`, `replay`, `Order`, `test_book.cpp`, `bench_book.cpp`, `Histogram`, `TopOfBook`, `generate_l3`?**
  _High betweenness centrality (0.206) - this node is a cross-community bridge._
- **Are the 6 inferred relationships involving `OrderBook` (e.g. with `test_slots_are_reused()` and `test_wide_book_bitmap()`) actually correct?**
  _`OrderBook` has 6 INFERRED edges - model-reasoned connections that need verification._
- **What connects `id`, `qty`, `side` to the rest of the system?**
  _143 weakly-connected nodes found - possible missing edges._
- **Should `order_book.hpp` be split into smaller, more focused modules?**
  _Cohesion score 0.09872241579558652 - nodes in this community are weakly interconnected._
- **Why does `Price` connect `OrderBook` to `order_book.hpp`, `OrderId`, `ReferenceBook`, `replay`, `Order`, `bench_book.cpp`, `TopOfBook`, `generate_l3`, `test_replay.cpp`, `Event`?**
  _High betweenness centrality (0.107) - this node is a cross-community bridge._
- **Are the 11 inferred relationships involving `replay()` (e.g. with `compute_features()` and `read_top()`) actually correct?**
  _`replay()` has 11 INFERRED edges - model-reasoned connections that need verification._
- **Should `OrderBook` be split into smaller, more focused modules?**
  _Cohesion score 0.05189873417721519 - nodes in this community are weakly interconnected._