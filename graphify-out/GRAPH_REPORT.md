# Graph Report - quantc++  (2026-12-19)

## Corpus Check
- 42 files · ~37,154 words
- Verdict: corpus is large enough that graph structure adds value.
- Unclassified: 4 file(s) not represented in the graph (top: (none) 4)

## Summary
- 704 nodes · 1509 edges · 41 communities (38 shown, 3 thin omitted)
- Extraction: 92% EXTRACTED · 8% INFERRED · 0% AMBIGUOUS · INFERRED: 125 edges (avg confidence: 0.86)
- Token cost: 0 input · 0 output

## Graph Freshness
- Built from commit: `eb070859`
- Run `git rev-parse HEAD` and compare to check if the graph is stale.
- Run `graphify update .` after code changes (no API cost).

## Community Hubs (Navigation)
- order_book.cpp
- OrderId
- ReferenceBook
- replay
- Order
- test_book.cpp
- timing.cpp
- test_events.cpp
- Histogram
- convert_feed.py
- test_research.py
- TopOfBook
- FileHeader
- generate_l3
- test_replay.cpp
- Event
- EventType
- load.py
- study.py
- OrderBook
- Quotes
- OrderBook::match
- argparse
- bench_book.cpp
- fetch_binance.py
- numpy
- Price
- fuzz_book.cpp
- Op
- Side
- Record
- LevelView
- Status
- Op
- Trade
- Loc
- Decoded
- load_day
- FitTests

## God Nodes (most connected - your core abstractions)
1. `OrderBook` - 66 edges
2. `Price` - 38 edges
3. `ReferenceBook` - 33 edges
4. `OrderId` - 31 edges
5. `replay()` - 26 edges
6. `Side` - 25 edges
7. `Histogram` - 23 edges
8. `Event` - 22 edges
9. `Qty` - 22 edges
10. `FileHeader` - 20 edges

## Surprising Connections (you probably didn't know these)
- `build_events()` --references--> `Quotes`  [EXTRACTED]
  scripts/convert_bookticker.py → concepts/03-signal-research/src/lobstar_research/load.py
- `write_file()` --references--> `Quotes`  [EXTRACTED]
  scripts/convert_bookticker.py → concepts/03-signal-research/src/lobstar_research/load.py
- `main()` --calls--> `replay()`  [INFERRED]
  concepts/02-replay-latency/tools/feature_dump.cpp → concepts/02-replay-latency/include/lobstar/replay.hpp
- `quotes()` --uses--> `Quotes`  [INFERRED]
  concepts/03-signal-research/tests/test_research.py → concepts/03-signal-research/src/lobstar_research/load.py
- `trades()` --uses--> `Trades`  [INFERRED]
  concepts/03-signal-research/tests/test_research.py → concepts/03-signal-research/src/lobstar_research/load.py

## Import Cycles
- None detected.

## Communities (41 total, 3 thin omitted)

### Community 1 - "order_book.cpp"
Cohesion: 0.12
Nodes (13): BookSide, bm, levels, Level, head, tail, total, OrderBook::dump() (+5 more)

### Community 2 - "OrderId"
Cohesion: 0.21
Nodes (9): IdIndex, entries_, Entry, key, slot, mask_, shift_, OrderId (+1 more)

### Community 3 - "ReferenceBook"
Cohesion: 0.14
Nodes (8): ReferenceBook, asks_, bids_, cfg_, idx_, Ord, id, qty

### Community 4 - "replay"
Cohesion: 0.07
Nodes (25): ClockMode, Fast, Scaled, mix(), ReplayOptions, mode, overhead_cycles, speed (+17 more)

### Community 5 - "Order"
Cohesion: 0.12
Nodes (11): Order, id, next, prev, price, qty, side, OrderPool (+3 more)

### Community 6 - "test_book.cpp"
Cohesion: 0.12
Nodes (22): BookConfig, max_orders, min_price, num_levels, OrderBook::OrderBook(), cfg(), check_valid(), test_cancel() (+14 more)

### Community 7 - "timing.cpp"
Cohesion: 0.13
Nodes (5): cycles(), sub_sat(), calibrate_cycles_per_ns(), cpu_model(), overhead_cycles()

### Community 8 - "test_events.cpp"
Cohesion: 0.08
Nodes (15): EventFile, base_, size_, EventFile::open(), EventFile::operator=(), EventFile::timestamps_sorted(), set_err(), write_event_file() (+7 more)

### Community 9 - "Histogram"
Cohesion: 0.16
Nodes (15): Histogram, counts_, kBuckets, kSub, kSubBits, sum_, total_, test_bucket_arithmetic() (+7 more)

### Community 10 - "convert_feed.py"
Cohesion: 0.08
Nodes (17): agg_trade(), ConvertTests, depth(), read_lobev(), snapshot(), write_jsonl(), Book, convert() (+9 more)

### Community 11 - "test_research.py"
Cohesion: 0.08
Nodes (6): FeatureSetTests, FormulaTests, GridTests, MetricTests, SplitTests, trades()

### Community 12 - "TopOfBook"
Cohesion: 0.12
Nodes (15): compute_features(), Features, imbalance, microprice, mid, read_top(), TopOfBook, ask (+7 more)

### Community 13 - "FileHeader"
Cohesion: 0.15
Nodes (12): FileHeader, event_count, event_size, magic, max_orders, min_price, num_levels, qty_unit (+4 more)

### Community 14 - "generate_l3"
Cohesion: 0.27
Nodes (8): GeneratedStream, events, header, generate_l2(), generate_l3(), make_event(), make_header(), test_generators_are_deterministic()

### Community 15 - "test_replay.cpp"
Cohesion: 0.18
Nodes (14): book_config_of(), keep(), replay(), apply_to_reference(), ev(), test_adapter_basic(), test_adapter_never_trades_on_crossing_update(), test_hand_built_stream() (+6 more)

### Community 16 - "Event"
Cohesion: 0.20
Nodes (8): Event, id, pad, price, qty, side, ts_ns, type

### Community 17 - "EventType"
Cohesion: 0.29
Nodes (7): EventType, Add, Cancel, LevelSet, Market, Modify, Trade

### Community 18 - "load.py"
Cohesion: 0.14
Nodes (10): DataError, _on_grid(), quotes_from_frame(), _to_units(), trades_from_frame(), validate_quotes(), validate_trades(), LoadTests (+2 more)

### Community 19 - "study.py"
Cohesion: 0.13
Nodes (11): fit_ols(), LinearModel, split_days(), day_rows(), fmt(), main(), make_plots(), model_sets() (+3 more)

### Community 20 - "OrderBook"
Cohesion: 0.12
Nodes (10): OrderBook, asks_, bids_, cfg_, index_, pool_, OrderBook::add_limit(), OrderBook::add_market() (+2 more)

### Community 21 - "Quotes"
Cohesion: 0.16
Nodes (11): build_day(), Dataset, imbalance(), _last_index_at_or_before(), micro_offset(), ofi_per_update(), _trailing(), Quotes (+3 more)

### Community 22 - "OrderBook::match"
Cohesion: 0.20
Nodes (7): LevelBitmap, kNone, levels_, opposite(), OrderBook::best_ask(), OrderBook::best_bid(), OrderBook::match()

### Community 24 - "argparse"
Cohesion: 0.22
Nodes (4): main(), build_events(), main(), write_file()

### Community 25 - "bench_book.cpp"
Cohesion: 0.26
Nodes (8): apply(), cpu_model(), cycles(), cycles_per_ns(), main(), make_ops(), Stats, samples

### Community 26 - "fetch_binance.py"
Cohesion: 0.24
Nodes (6): download(), expected_checksum(), fetch_one(), fetch_text(), main(), sha256_of()

### Community 27 - "numpy"
Cohesion: 0.31
Nodes (5): hit_rate(), r2_oos(), score(), spearman(), usable()

### Community 28 - "Price"
Cohesion: 0.32
Nodes (4): Price, LevelAdapter, min_price_, apply()

### Community 29 - "fuzz_book.cpp"
Cohesion: 0.20
Nodes (3): die(), main(), status_name()

### Community 30 - "Op"
Cohesion: 0.18
Nodes (11): Kind, AddCross, AddRest, Cancel, Market, Op, id, kind (+3 more)

### Community 31 - "Side"
Cohesion: 0.35
Nodes (4): Qty, Side, Buy, Sell

### Community 32 - "Record"
Cohesion: 0.18
Nodes (9): Record, ask, ask_qty, bid, bid_qty, imbalance, microprice, mid (+1 more)

### Community 33 - "LevelView"
Cohesion: 0.20
Nodes (8): LevelView, orders, price, side, total, OrderView, id, qty

### Community 34 - "Status"
Cohesion: 0.25
Nodes (8): Status, DuplicateId, InvalidId, NotFound, Ok, PoolFull, PriceOutOfRange, ZeroQty

### Community 35 - "Op"
Cohesion: 0.25
Nodes (8): Op, Add, Bad, Cancel, LevelSet, Market, Modify, Trade

### Community 36 - "Trade"
Cohesion: 0.29
Nodes (6): Trade, aggressor_id, aggressor_side, price, qty, resting_id

### Community 37 - "Loc"
Cohesion: 0.29
Nodes (4): Loc, it, price, side

### Community 38 - "Decoded"
Cohesion: 0.29
Nodes (7): decode(), Decoded, id, op, price, qty, side

### Community 39 - "load_day"
Cohesion: 0.53
Nodes (3): load_day(), read_quotes(), read_trades()

## Knowledge Gaps
- **151 isolated node(s):** `row`, `bid`, `ask`, `bid_qty`, `ask_qty` (+146 more)
  These have ≤1 connection - possible missing edges. (Counts symbols only; 289 node(s) total have ≤1 connection when file, concept and rationale nodes are included.)
- **3 thin communities (<3 nodes) omitted from report** — run `graphify query` to explore isolated nodes.

## Suggested Questions
_Questions this graph is uniquely positioned to answer:_

- **Why does `OrderBook` connect `OrderBook` to `replay.hpp`, `order_book.cpp`, `OrderId`, `LevelView`, `Order`, `test_book.cpp`, `TopOfBook`, `generate_l3`, `test_replay.cpp`, `OrderBook::match`, `bench_book.cpp`, `Price`?**
  _High betweenness centrality (0.122) - this node is a cross-community bridge._
- **Are the 6 inferred relationships involving `OrderBook` (e.g. with `test_slots_are_reused()` and `test_wide_book_bitmap()`) actually correct?**
  _`OrderBook` has 6 INFERRED edges - model-reasoned connections that need verification._
- **What connects `row`, `bid`, `ask` to the rest of the system?**
  _151 weakly-connected nodes found - possible missing edges._
- **Should `order_book.cpp` be split into smaller, more focused modules?**
  _Cohesion score 0.11594202898550725 - nodes in this community are weakly interconnected._
- **Why does `replay()` connect `test_replay.cpp` to `replay.hpp`, `replay`, `Decoded`, `timing.cpp`, `test_events.cpp`, `TopOfBook`, `Event`, `OrderBook`, `Price`?**
  _High betweenness centrality (0.066) - this node is a cross-community bridge._
- **Should `ReferenceBook` be split into smaller, more focused modules?**
  _Cohesion score 0.13725490196078433 - nodes in this community are weakly interconnected._
- **Why does `Price` connect `Price` to `replay.hpp`, `order_book.cpp`, `LevelView`, `ReferenceBook`, `Trade`, `Order`, `test_book.cpp`, `Loc`, `Decoded`, `TopOfBook`, `generate_l3`, `test_replay.cpp`, `Event`, `OrderBook`, `OrderBook::match`, `Op`, `Side`?**
  _High betweenness centrality (0.064) - this node is a cross-community bridge._