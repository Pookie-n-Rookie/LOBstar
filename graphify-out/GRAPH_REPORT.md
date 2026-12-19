# Graph Report - quantc++  (2026-12-19)

## Corpus Check
- 86 files · ~161,539 words
- Verdict: corpus is large enough that graph structure adds value.
- Unclassified: 4 file(s) not represented in the graph (top: (none) 4)

## Summary
- 1587 nodes · 3334 edges · 84 communities (79 shown, 5 thin omitted)
- Extraction: 88% EXTRACTED · 12% INFERRED · 0% AMBIGUOUS · INFERRED: 384 edges (avg confidence: 0.85)
- Token cost: 0 input · 0 output

## Graph Freshness
- Built from commit: `f85fd25e`
- Run `git rev-parse HEAD` and compare to check if the graph is stale.
- Run `graphify update .` after code changes (no API cost).

## Community Hubs (Navigation)
- .deliver
- OrderId
- ReferenceBook
- replay
- Order
- test_book.cpp
- timing.cpp
- EventFile::open
- Histogram
- test_convert_feed.py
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
- convert_bookticker.py
- bench_book.cpp
- fetch_binance.py
- DayResult
- run_events
- fuzz_book.cpp
- argparse
- Price
- Record
- LevelView
- Status
- Op
- LiveView.tsx
- test_pnl.cpp
- Ns
- results/page.tsx
- FitTests
- SpscQueue
- test_strategy.cpp
- Snapshot
- SignalModel
- queue_bench.cpp
- RiskManager
- package.json
- EventFile
- test_convert_bookticker.py
- test_spsc.cpp
- LiveTick
- fit.py
- quotes
- compilerOptions
- run_sweeps.py
- BacktestConfig
- test_simulator.cpp
- TopQuote
- json
- run.py
- SignalFeatures
- SnapFill
- MutexQueue
- test_snapshot.cpp
- Op
- SimStats
- FillModel
- SideState
- Event
- PipelineResult
- SimExchange
- layout.tsx
- live_engine.cpp
- BookConfig
- MarkoutResult
- bridge.mjs
- Quote
- EquityPoint
- View
- dependencies
- scripts
- next.config.mjs

## God Nodes (most connected - your core abstractions)
1. `OrderBook` - 66 edges
2. `run_events()` - 64 edges
3. `Price` - 58 edges
4. `SimExchange` - 54 edges
5. `Ns` - 45 edges
6. `OrderId` - 42 edges
7. `DayResult` - 41 edges
8. `Snapshot` - 40 edges
9. `Qty` - 35 edges
10. `Side` - 34 edges

## Surprising Connections (you probably didn't know these)
- `convert()` --references--> `Quotes`  [EXTRACTED]
  scripts/convert_bookticker.py → concepts/03-signal-research/src/lobstar_research/load.py
- `quote_events()` --references--> `Quotes`  [EXTRACTED]
  scripts/convert_bookticker.py → concepts/03-signal-research/src/lobstar_research/load.py
- `convert()` --references--> `Trades`  [EXTRACTED]
  scripts/convert_bookticker.py → concepts/03-signal-research/src/lobstar_research/load.py
- `trade_events()` --references--> `Trades`  [EXTRACTED]
  scripts/convert_bookticker.py → concepts/03-signal-research/src/lobstar_research/load.py
- `run_events()` --calls--> `replay`  [INFERRED]
  concepts/04-market-making/src/backtest.cpp → concepts/04-market-making/include/lobstar/backtest.hpp

## Import Cycles
- None detected.

## Communities (84 total, 5 thin omitted)

### Community 1 - ".deliver"
Cohesion: 0.26
Nodes (14): test_arriving_behind_the_best_price_only_fills_on_a_trade_through(), test_ask_side_mirrors_the_bid_side(), test_best_price_moving_through_us_fills_us(), test_cancel_of_a_filled_order_is_counted_as_too_late(), test_improving_the_price_puts_us_first(), test_join_best_bid_queue_is_displayed_size(), test_order_before_any_quote_is_rejected(), test_partial_fill_then_cancel() (+6 more)

### Community 2 - "OrderId"
Cohesion: 0.22
Nodes (7): IdIndex, entries_, Entry, key, slot, mask_, shift_

### Community 3 - "ReferenceBook"
Cohesion: 0.09
Nodes (21): OrderId, Price, Qty, ReferenceBook, asks_, bids_, cfg_, idx_ (+13 more)

### Community 4 - "replay"
Cohesion: 0.07
Nodes (25): ClockMode, Fast, Scaled, mix(), ReplayOptions, mode, overhead_cycles, speed (+17 more)

### Community 5 - "Order"
Cohesion: 0.13
Nodes (11): Order, id, next, prev, price, qty, side, OrderPool (+3 more)

### Community 6 - "test_book.cpp"
Cohesion: 0.18
Nodes (16): check_valid(), test_cancel(), test_crossing_order_fills_at_resting_price(), test_empty_book(), test_market_order_sweeps_levels_and_discards_remainder(), test_modify_increase_loses_priority(), test_modify_price_can_match(), test_modify_reduce_keeps_priority() (+8 more)

### Community 7 - "timing.cpp"
Cohesion: 0.14
Nodes (5): cycles(), sub_sat(), calibrate_cycles_per_ns(), cpu_model(), overhead_cycles()

### Community 8 - "EventFile::open"
Cohesion: 0.12
Nodes (11): EventFile::open(), EventFile::operator=(), set_err(), write_event_file(), slurp(), spit(), test_empty_file(), test_rejects_damaged_files() (+3 more)

### Community 9 - "Histogram"
Cohesion: 0.09
Nodes (27): Histogram, counts_, kBuckets, kSub, kSubBits, sum_, total_, test_bucket_arithmetic() (+19 more)

### Community 10 - "test_convert_feed.py"
Cohesion: 0.24
Nodes (6): agg_trade(), ConvertTests, depth(), read_lobev(), snapshot(), write_jsonl()

### Community 11 - "test_research.py"
Cohesion: 0.08
Nodes (8): FeatureSetTests, FormulaTests, GridTests, MetricTests, NoLookaheadTests, random_day(), SplitTests, trades()

### Community 12 - "TopOfBook"
Cohesion: 0.14
Nodes (15): compute_features(), Features, imbalance, microprice, mid, read_top(), TopOfBook, ask (+7 more)

### Community 13 - "FileHeader"
Cohesion: 0.14
Nodes (12): FileHeader, event_count, event_size, magic, max_orders, min_price, num_levels, qty_unit (+4 more)

### Community 14 - "generate_l3"
Cohesion: 0.27
Nodes (8): GeneratedStream, events, header, generate_l2(), generate_l3(), make_event(), make_header(), test_generators_are_deterministic()

### Community 15 - "test_replay.cpp"
Cohesion: 0.22
Nodes (11): book_config_of(), keep(), replay(), apply_to_reference(), ev(), test_hand_built_stream(), test_hook_sees_every_event_and_book_state(), test_level2_replay_reproduces_the_feed_state() (+3 more)

### Community 16 - "Event"
Cohesion: 0.40
Nodes (15): book(), config(), level(), quote(), scenario(), signal(), test_kill_switch_stops_all_quoting(), test_latency_an_order_arriving_at_the_same_instant_as_a_trade_does_not_catch_it() (+7 more)

### Community 17 - "EventType"
Cohesion: 0.29
Nodes (7): EventType, Add, Cancel, LevelSet, Market, Modify, Trade

### Community 18 - "load.py"
Cohesion: 0.19
Nodes (10): DataError, load_day(), _on_grid(), quotes_from_frame(), read_quotes(), read_trades(), _to_units(), Trades (+2 more)

### Community 19 - "study.py"
Cohesion: 0.16
Nodes (13): hit_rate(), r2_oos(), score(), spearman(), usable(), day_rows(), fmt(), main() (+5 more)

### Community 20 - "OrderBook"
Cohesion: 0.08
Nodes (24): OrderBook, asks_, bids_, BookSide, bm, levels, cfg_, index_ (+16 more)

### Community 21 - "Quotes"
Cohesion: 0.21
Nodes (7): build_day(), Dataset, imbalance(), _last_index_at_or_before(), micro_offset(), ofi_per_update(), _trailing()

### Community 22 - "OrderBook::match"
Cohesion: 0.22
Nodes (6): LevelBitmap, kNone, levels_, OrderBook::best_ask(), OrderBook::best_bid(), OrderBook::match()

### Community 24 - "convert_bookticker.py"
Cohesion: 0.17
Nodes (5): convert(), main(), merge_sorted(), quote_events(), trade_events()

### Community 25 - "bench_book.cpp"
Cohesion: 0.24
Nodes (8): apply(), cpu_model(), cycles(), cycles_per_ns(), main(), make_ops(), Stats, samples

### Community 26 - "fetch_binance.py"
Cohesion: 0.22
Nodes (6): download(), expected_checksum(), fetch_one(), fetch_text(), main(), sha256_of()

### Community 27 - "DayResult"
Cohesion: 0.07
Nodes (28): DayResult, bought_lots, cycles_per_ns, decision_cycles, equity_after_liquidation_usd, equity_curve, equity_usd, error (+20 more)

### Community 28 - "run_events"
Cohesion: 0.13
Nodes (7): PnlTracker, cfg_, have_mid_, max_abs_position_, max_drawdown_, peak_, run_events()

### Community 29 - "fuzz_book.cpp"
Cohesion: 0.18
Nodes (3): die(), main(), status_name()

### Community 30 - "argparse"
Cohesion: 0.16
Nodes (9): main(), Book, convert(), emit(), emit_level(), in_window(), ConvertError, load() (+1 more)

### Community 31 - "Price"
Cohesion: 0.09
Nodes (22): opposite(), Side, Buy, Sell, Trade, aggressor_id, aggressor_side, price (+14 more)

### Community 32 - "Record"
Cohesion: 0.18
Nodes (9): Record, ask, ask_qty, bid, bid_qty, imbalance, microprice, mid (+1 more)

### Community 33 - "LevelView"
Cohesion: 0.15
Nodes (8): LevelView, orders, price, side, total, OrderView, id, qty

### Community 34 - "Status"
Cohesion: 0.25
Nodes (8): Status, DuplicateId, InvalidId, NotFound, Ok, PoolFull, PriceOutOfRange, ZeroQty

### Community 35 - "Op"
Cohesion: 0.25
Nodes (8): Op, Add, Bad, Cancel, LevelSet, Market, Modify, Trade

### Community 36 - "LiveView.tsx"
Cohesion: 0.08
Nodes (32): LivePage(), metadata, CanvasPanel(), DrawFn, LiveView(), Stats, STATUS_TEXT, Panel() (+24 more)

### Community 37 - "test_pnl.cpp"
Cohesion: 0.13
Nodes (21): MarkoutTracker, fills_, next_, sum_, sum_lots_, fill(), test_adverse_selection_example(), test_buy_below_mid_earns_the_gap_immediately() (+13 more)

### Community 38 - "Ns"
Cohesion: 0.07
Nodes (29): Ns, SignalEngine, cur_, cur_mid_, first_ts_, flow_l_, flow_s_, have_first_ (+21 more)

### Community 39 - "results/page.tsx"
Cohesion: 0.09
Nodes (26): fix(), metadata, pick(), Results(), Section(), Axes(), BarItem, Bars() (+18 more)

### Community 41 - "SpscQueue"
Cohesion: 0.07
Nodes (20): SpscQueue, head_, head_cache_, mask_, slots_, tail_, tail_cache_, Ctx (+12 more)

### Community 42 - "test_strategy.cpp"
Cohesion: 0.06
Nodes (52): decide_quotes(), QuoteDecision, ask, ask_pulled_by_signal, bid, bid_pulled_by_signal, SideQuote, active (+44 more)

### Community 43 - "Snapshot"
Cohesion: 0.07
Nodes (29): Snapshot, aq, ask, ask_qty, bid, bid_qty, bq, dropped (+21 more)

### Community 44 - "SignalModel"
Cohesion: 0.06
Nodes (34): SignalModel, c_imbalance, c_ofi, c_ofi_w, c_past_ret, c_past_ret_w, c_trade_flow, c_trade_flow_w (+26 more)

### Community 45 - "queue_bench.cpp"
Cohesion: 0.13
Nodes (20): Cli, capacity, cpu_c, cpu_p, file, items, mode, Item (+12 more)

### Community 46 - "RiskManager"
Cohesion: 0.18
Nodes (6): RiskManager, p_, RiskParams, max_loss_usd, max_position_lots, stale_after_ns

### Community 47 - "package.json"
Cohesion: 0.13
Nodes (21): description, devDependencies, postcss@^8.5.35, tailwindcss@^4.3.5, @tailwindcss/postcss@^4.3.5, @types/node@^26.6.12, @types/react@^19.3.4, @types/react-dom@^19.3.0 (+13 more)

### Community 48 - "EventFile"
Cohesion: 0.22
Nodes (6): EventFile, base_, size_, EventFile::timestamps_sorted(), run_pipeline_threads(), run_day()

### Community 49 - "test_convert_bookticker.py"
Cohesion: 0.29
Nodes (4): Quotes, ConverterTests, random_market(), write_and_read()

### Community 50 - "test_spsc.cpp"
Cohesion: 0.15
Nodes (10): Item, a, b, c, seq, stress(), test_two_threads_mutex_baseline(), test_two_threads_spsc_large_ring() (+2 more)

### Community 51 - "LiveTick"
Cohesion: 0.10
Nodes (20): LiveTick, ask, bid, cycles_per_ns, decision_cycles, equity_usd, fees_usd, fill_log (+12 more)

### Community 52 - "fit.py"
Cohesion: 0.21
Nodes (3): fit_ols(), LinearModel, split_days()

### Community 53 - "quotes"
Cohesion: 0.24
Nodes (4): validate_quotes(), LoadTests, OfiTests, quotes()

### Community 54 - "compilerOptions"
Cohesion: 0.11
Nodes (18): compilerOptions, allowJs, esModuleInterop, incremental, isolatedModules, jsx, lib, module (+10 more)

### Community 55 - "run_sweeps.py"
Cohesion: 0.36
Nodes (5): experiments(), main(), job(), run_config(), totals()

### Community 56 - "BacktestConfig"
Cohesion: 0.10
Nodes (19): BacktestConfig, equity_sample_ns, keep_fills, markout_horizons_ns, on_tick, pnl, replay, risk (+11 more)

### Community 57 - "test_simulator.cpp"
Cohesion: 0.22
Nodes (13): Fixture, ex, test_a_level_behind_the_best_keeps_its_queue_position(), test_arrival_exactly_at_an_event_time_is_processed_after_the_event(), test_ask_side_new_best_price_puts_us_first(), test_behind_order_goes_to_the_back_when_the_best_price_returns(), test_conservative_queue_clamps_but_never_assumes_cancels_help(), test_latency_order_arrives_late_and_sees_the_later_book() (+5 more)

### Community 58 - "TopQuote"
Cohesion: 0.10
Nodes (20): Order, arrive_ts, behind, cancel_ts, id, price, queue_ahead, remaining (+12 more)

### Community 59 - "json"
Cohesion: 0.25
Nodes (6): main(), style(), usd(), fetch_snapshot(), main(), record()

### Community 60 - "run.py"
Cohesion: 0.23
Nodes (7): die(), main(), shutdown(), port_open(), serve(), wait_port(), wsl_path()

### Community 61 - "SignalFeatures"
Cohesion: 0.25
Nodes (8): SignalFeatures, imbalance, ofi, ofi_w, past_ret, past_ret_w, trade_flow, trade_flow_w

### Community 62 - "SnapFill"
Cohesion: 0.15
Nodes (12): SnapFill, pad, price, qty, side, ts_ns, SnapQuote, live (+4 more)

### Community 63 - "MutexQueue"
Cohesion: 0.18
Nodes (6): MutexQueue, head_, m_, mask_, slots_, tail_

### Community 64 - "test_snapshot.cpp"
Cohesion: 0.29
Nodes (9): to_json(), has(), sample(), test_buffer_too_small_returns_zero_instead_of_overflowing(), test_fields_and_values(), test_kinds(), test_more_fills_than_capacity_are_clipped(), test_no_fills_gives_empty_list() (+1 more)

### Community 65 - "Op"
Cohesion: 0.18
Nodes (11): Kind, AddCross, AddRest, Cancel, Market, Op, id, kind (+3 more)

### Community 66 - "SimStats"
Cohesion: 0.18
Nodes (11): SimStats, cancel_too_late, cancelled, filled_lots, fills, fills_quote_through, fills_trade_at_price, fills_trade_through (+3 more)

### Community 67 - "FillModel"
Cohesion: 0.67
Nodes (3): FillModel, Conservative, Proportional

### Community 68 - "SideState"
Cohesion: 0.33
Nodes (6): SideState, ever_sent, has, id, last_send, price

### Community 69 - "Event"
Cohesion: 0.20
Nodes (8): Event, id, pad, price, qty, side, ts_ns, type

### Community 70 - "PipelineResult"
Cohesion: 0.22
Nodes (9): PipelineResult, ask, bid, events, has_ask, has_bid, seconds, trade_hash (+1 more)

### Community 71 - "SimExchange"
Cohesion: 0.10
Nodes (16): FillCause, QuoteThrough, TradeAtPrice, TradeThrough, SimConfig, latency_ns, model, SimExchange (+8 more)

### Community 72 - "layout.tsx"
Cohesion: 0.22
Nodes (4): metadata, parts, next@^16.5.3, next

### Community 73 - "live_engine.cpp"
Cohesion: 0.15
Nodes (4): fill_common(), main(), push_blocking(), usage()

### Community 74 - "BookConfig"
Cohesion: 0.25
Nodes (6): BookConfig, max_orders, min_price, num_levels, OrderBook::OrderBook(), cfg()

### Community 75 - "MarkoutResult"
Cohesion: 0.25
Nodes (8): MarkoutResult, fills, horizon_s, lots, mean_ticks, mean_ticks_buys, mean_ticks_by_lot, mean_ticks_sells

### Community 76 - "bridge.mjs"
Cohesion: 0.32
Nodes (6): broadcast(), connect(), ENGINE_PORT, status(), WS_PORT, wss

### Community 77 - "Quote"
Cohesion: 0.29
Nodes (6): Quote, live, open, price, queue_ahead, remaining

### Community 78 - "EquityPoint"
Cohesion: 0.33
Nodes (5): EquityPoint, equity_usd, mid_ticks, position_lots, ts

### Community 79 - "View"
Cohesion: 0.33
Nodes (6): View, behind, found, live, queue_ahead, remaining

### Community 80 - "dependencies"
Cohesion: 0.33
Nodes (6): dependencies, react@^19.3.1, react-dom@^19.3.1, ws@^8.23.4, react-dom, ws

### Community 81 - "scripts"
Cohesion: 0.33
Nodes (6): scripts, bridge, build, dev, start, typecheck

## Knowledge Gaps
- **446 isolated node(s):** `AddRest`, `AddCross`, `Cancel`, `Market`, `kind` (+441 more)
  These have ≤1 connection - possible missing edges. (Counts symbols only; 716 node(s) total have ≤1 connection when file, concept and rationale nodes are included.)
- **5 thin communities (<3 nodes) omitted from report** — run `graphify query` to explore isolated nodes.

## Suggested Questions
_Questions this graph is uniquely positioned to answer:_

- **Why does `Price` connect `ReferenceBook` to `replay.hpp`, `.deliver`, `Order`, `TopOfBook`, `generate_l3`, `test_replay.cpp`, `Event`, `OrderBook`, `OrderBook::match`, `run_events`, `Price`, `LevelView`, `test_pnl.cpp`, `test_strategy.cpp`, `SignalModel`, `test_simulator.cpp`, `TopQuote`, `Op`, `SideState`, `Event`, `PipelineResult`, `BookConfig`, `Quote`?**
  _High betweenness centrality (0.087) - this node is a cross-community bridge._
- **Are the 6 inferred relationships involving `OrderBook` (e.g. with `test_slots_are_reused()` and `test_wide_book_bitmap()`) actually correct?**
  _`OrderBook` has 6 INFERRED edges - model-reasoned connections that need verification._
- **What connects `AddRest`, `AddCross`, `Cancel` to the rest of the system?**
  _446 weakly-connected nodes found - possible missing edges._
- **Should `ReferenceBook` be split into smaller, more focused modules?**
  _Cohesion score 0.09080841638981174 - nodes in this community are weakly interconnected._
- **Why does `run_events()` connect `run_events` to `.deliver`, `Histogram`, `TopOfBook`, `Event`, `event_file.hpp`, `DayResult`, `test_pnl.cpp`, `Ns`, `test_strategy.cpp`, `SignalModel`, `RiskManager`, `EventFile`, `BacktestConfig`, `test_simulator.cpp`, `TopQuote`, `Event`, `SimExchange`, `live_engine.cpp`, `BookConfig`?**
  _High betweenness centrality (0.073) - this node is a cross-community bridge._
- **Are the 55 inferred relationships involving `run_events()` (e.g. with `read_top()` and `.record()`) actually correct?**
  _`run_events()` has 55 INFERRED edges - model-reasoned connections that need verification._
- **Should `replay` be split into smaller, more focused modules?**
  _Cohesion score 0.07407407407407407 - nodes in this community are weakly interconnected._