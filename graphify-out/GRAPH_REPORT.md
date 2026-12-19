# Graph Report - quantc++  (2026-12-19)

## Corpus Check
- 87 files · ~162,221 words
- Verdict: corpus is large enough that graph structure adds value.
- Unclassified: 4 file(s) not represented in the graph (top: (none) 4)

## Summary
- 1592 nodes · 3348 edges · 88 communities (81 shown, 7 thin omitted)
- Extraction: 89% EXTRACTED · 11% INFERRED · 0% AMBIGUOUS · INFERRED: 384 edges (avg confidence: 0.85)
- Token cost: 0 input · 0 output

## Graph Freshness
- Built from commit: `7c3eebc5`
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
- SignalEngine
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
- MarkoutTracker
- quotes
- compilerOptions
- run_sweeps.py
- BacktestConfig
- SpscQueue
- TopQuote
- json
- run.py
- SignalFeatures
- SnapFill
- MutexQueue
- test_snapshot.cpp
- Op
- SimStats
- SimConfig
- SideState
- Event
- Window
- SimExchange
- numpy
- live_engine.cpp
- order_book.cpp
- MarkoutResult
- signal.cpp
- Quote
- EquityPoint
- View
- test_signal.cpp
- Fill
- next.config.mjs
- finish
- Kind
- .stats
- SignalEngine::on_trade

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
10. `SignalEngine` - 34 edges

## Surprising Connections (you probably didn't know these)
- `convert()` --references--> `Trades`  [EXTRACTED]
  scripts/convert_bookticker.py → concepts/03-signal-research/src/lobstar_research/load.py
- `trade_events()` --references--> `Trades`  [EXTRACTED]
  scripts/convert_bookticker.py → concepts/03-signal-research/src/lobstar_research/load.py
- `convert()` --references--> `Quotes`  [EXTRACTED]
  scripts/convert_bookticker.py → concepts/03-signal-research/src/lobstar_research/load.py
- `quote_events()` --references--> `Quotes`  [EXTRACTED]
  scripts/convert_bookticker.py → concepts/03-signal-research/src/lobstar_research/load.py
- `run_events()` --calls--> `replay`  [INFERRED]
  concepts/04-market-making/src/backtest.cpp → concepts/04-market-making/include/lobstar/backtest.hpp

## Import Cycles
- None detected.

## Communities (88 total, 7 thin omitted)

### Community 1 - ".deliver"
Cohesion: 0.20
Nodes (23): test_a_level_behind_the_best_keeps_its_queue_position(), test_arrival_exactly_at_an_event_time_is_processed_after_the_event(), test_arriving_behind_the_best_price_only_fills_on_a_trade_through(), test_ask_side_mirrors_the_bid_side(), test_ask_side_new_best_price_puts_us_first(), test_behind_order_goes_to_the_back_when_the_best_price_returns(), test_best_price_moving_through_us_fills_us(), test_conservative_queue_clamps_but_never_assumes_cancels_help() (+15 more)

### Community 2 - "OrderId"
Cohesion: 0.23
Nodes (7): IdIndex, entries_, Entry, key, slot, mask_, shift_

### Community 3 - "ReferenceBook"
Cohesion: 0.10
Nodes (19): OrderId, Qty, Side, Buy, Sell, OrderBook::add_market(), ReferenceBook, asks_ (+11 more)

### Community 4 - "replay"
Cohesion: 0.07
Nodes (25): ClockMode, Fast, Scaled, mix(), ReplayOptions, mode, overhead_cycles, speed (+17 more)

### Community 5 - "Order"
Cohesion: 0.12
Nodes (11): Order, id, next, prev, price, qty, side, OrderPool (+3 more)

### Community 6 - "test_book.cpp"
Cohesion: 0.21
Nodes (16): check_valid(), test_cancel(), test_crossing_order_fills_at_resting_price(), test_empty_book(), test_market_order_sweeps_levels_and_discards_remainder(), test_modify_increase_loses_priority(), test_modify_price_can_match(), test_modify_reduce_keeps_priority() (+8 more)

### Community 7 - "timing.cpp"
Cohesion: 0.14
Nodes (5): cycles(), sub_sat(), calibrate_cycles_per_ns(), cpu_model(), overhead_cycles()

### Community 8 - "EventFile::open"
Cohesion: 0.12
Nodes (11): EventFile::open(), EventFile::operator=(), set_err(), write_event_file(), slurp(), spit(), test_empty_file(), test_rejects_damaged_files() (+3 more)

### Community 9 - "Histogram"
Cohesion: 0.10
Nodes (26): Histogram, counts_, kBuckets, kSub, kSubBits, sum_, total_, test_bucket_arithmetic() (+18 more)

### Community 10 - "test_convert_feed.py"
Cohesion: 0.23
Nodes (6): agg_trade(), ConvertTests, depth(), read_lobev(), snapshot(), write_jsonl()

### Community 11 - "test_research.py"
Cohesion: 0.07
Nodes (6): FeatureSetTests, FormulaTests, GridTests, MetricTests, SplitTests, trades()

### Community 12 - "TopOfBook"
Cohesion: 0.12
Nodes (15): compute_features(), Features, imbalance, microprice, mid, TopOfBook, ask, ask_qty (+7 more)

### Community 13 - "FileHeader"
Cohesion: 0.14
Nodes (12): FileHeader, event_count, event_size, magic, max_orders, min_price, num_levels, qty_unit (+4 more)

### Community 14 - "generate_l3"
Cohesion: 0.27
Nodes (8): GeneratedStream, events, header, generate_l2(), generate_l3(), make_event(), make_header(), test_generators_are_deterministic()

### Community 15 - "test_replay.cpp"
Cohesion: 0.17
Nodes (14): book_config_of(), read_top(), keep(), replay(), apply_to_reference(), test_adapter_basic(), test_adapter_never_trades_on_crossing_update(), test_hand_built_stream() (+6 more)

### Community 16 - "Event"
Cohesion: 0.40
Nodes (15): book(), config(), level(), quote(), scenario(), signal(), test_kill_switch_stops_all_quoting(), test_latency_an_order_arriving_at_the_same_instant_as_a_trade_does_not_catch_it() (+7 more)

### Community 17 - "EventType"
Cohesion: 0.29
Nodes (7): EventType, Add, Cancel, LevelSet, Market, Modify, Trade

### Community 18 - "load.py"
Cohesion: 0.18
Nodes (12): load_day(), _on_grid(), Quotes, quotes_from_frame(), read_quotes(), read_trades(), _to_units(), Trades (+4 more)

### Community 19 - "study.py"
Cohesion: 0.13
Nodes (11): fit_ols(), LinearModel, split_days(), day_rows(), fmt(), main(), make_plots(), model_sets() (+3 more)

### Community 20 - "OrderBook"
Cohesion: 0.09
Nodes (14): OrderBook, asks_, bids_, BookSide, bm, levels, cfg_, index_ (+6 more)

### Community 21 - "Quotes"
Cohesion: 0.21
Nodes (7): build_day(), Dataset, imbalance(), _last_index_at_or_before(), micro_offset(), ofi_per_update(), _trailing()

### Community 22 - "OrderBook::match"
Cohesion: 0.16
Nodes (8): LevelBitmap, kNone, levels_, opposite(), OrderBook::best_ask(), OrderBook::best_bid(), OrderBook::match(), OrderBook::remove()

### Community 24 - "convert_bookticker.py"
Cohesion: 0.23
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
Cohesion: 0.20
Nodes (8): Book, convert(), emit(), emit_level(), in_window(), ConvertError, load(), main()

### Community 31 - "Price"
Cohesion: 0.10
Nodes (17): Price, Trade, aggressor_id, aggressor_side, price, qty, resting_id, LevelAdapter (+9 more)

### Community 32 - "Record"
Cohesion: 0.18
Nodes (9): Record, ask, ask_qty, bid, bid_qty, imbalance, microprice, mid (+1 more)

### Community 33 - "LevelView"
Cohesion: 0.17
Nodes (9): LevelView, orders, price, side, total, OrderView, id, qty (+1 more)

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
Cohesion: 0.23
Nodes (16): fill(), test_adverse_selection_example(), test_buy_below_mid_earns_the_gap_immediately(), test_fees_and_rebates(), test_identity_cash_plus_position_times_mid_minus_fees_on_random_paths(), test_inventory_pnl_is_position_times_mid_change(), test_liquidation_cost_crosses_half_the_spread_plus_fee(), test_markout_buy_is_mid_after_minus_price() (+8 more)

### Community 38 - "SignalEngine"
Cohesion: 0.11
Nodes (15): SignalEngine, cur_, cur_mid_, first_ts_, flow_l_, flow_s_, have_first_, have_prev_ (+7 more)

### Community 39 - "results/page.tsx"
Cohesion: 0.08
Nodes (29): Home(), parts, usd(), fix(), metadata, pick(), Results(), Section() (+21 more)

### Community 41 - "SpscQueue"
Cohesion: 0.12
Nodes (13): Ctx, base_ts, fills_seen, seq, sh, t0, send_all(), Shared (+5 more)

### Community 42 - "test_strategy.cpp"
Cohesion: 0.05
Nodes (58): TopQuote, ask, ask_qty, bid, bid_qty, valid, decide_quotes(), QuoteDecision (+50 more)

### Community 43 - "Snapshot"
Cohesion: 0.07
Nodes (29): Snapshot, aq, ask, ask_qty, bid, bid_qty, bq, dropped (+21 more)

### Community 44 - "SignalModel"
Cohesion: 0.14
Nodes (12): SignalModel, c_imbalance, c_ofi, c_ofi_w, c_past_ret, c_past_ret_w, c_trade_flow, c_trade_flow_w (+4 more)

### Community 45 - "queue_bench.cpp"
Cohesion: 0.13
Nodes (20): Cli, capacity, cpu_c, cpu_p, file, items, mode, Item (+12 more)

### Community 46 - "RiskManager"
Cohesion: 0.18
Nodes (6): RiskManager, p_, RiskParams, max_loss_usd, max_position_lots, stale_after_ns

### Community 47 - "package.json"
Cohesion: 0.05
Nodes (45): metadata, RootLayout(), broadcast(), connect(), ENGINE_PORT, status(), WS_PORT, wss (+37 more)

### Community 48 - "EventFile"
Cohesion: 0.12
Nodes (15): EventFile, base_, size_, EventFile::timestamps_sorted(), PipelineResult, ask, bid, events (+7 more)

### Community 49 - "test_convert_bookticker.py"
Cohesion: 0.38
Nodes (3): ConverterTests, random_market(), write_and_read()

### Community 50 - "test_spsc.cpp"
Cohesion: 0.15
Nodes (10): Item, a, b, c, seq, stress(), test_two_threads_mutex_baseline(), test_two_threads_spsc_large_ring() (+2 more)

### Community 51 - "LiveTick"
Cohesion: 0.10
Nodes (20): LiveTick, ask, bid, cycles_per_ns, decision_cycles, equity_usd, fees_usd, fill_log (+12 more)

### Community 52 - "MarkoutTracker"
Cohesion: 0.19
Nodes (5): MarkoutTracker, fills_, next_, sum_, sum_lots_

### Community 53 - "quotes"
Cohesion: 0.17
Nodes (5): DataError, validate_quotes(), LoadTests, OfiTests, quotes()

### Community 54 - "compilerOptions"
Cohesion: 0.11
Nodes (18): compilerOptions, allowJs, esModuleInterop, incremental, isolatedModules, jsx, lib, module (+10 more)

### Community 55 - "run_sweeps.py"
Cohesion: 0.24
Nodes (6): main(), experiments(), main(), job(), run_config(), totals()

### Community 56 - "BacktestConfig"
Cohesion: 0.10
Nodes (19): BacktestConfig, equity_sample_ns, keep_fills, markout_horizons_ns, on_tick, pnl, replay, risk (+11 more)

### Community 57 - "SpscQueue"
Cohesion: 0.15
Nodes (7): SpscQueue, head_, head_cache_, mask_, slots_, tail_, tail_cache_

### Community 58 - "TopQuote"
Cohesion: 0.10
Nodes (17): FillCause, QuoteThrough, TradeAtPrice, TradeThrough, Order, arrive_ts, behind, cancel_ts (+9 more)

### Community 59 - "json"
Cohesion: 0.25
Nodes (6): main(), style(), usd(), fetch_snapshot(), main(), record()

### Community 60 - "run.py"
Cohesion: 0.24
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
Cohesion: 0.33
Nodes (6): Op, id, kind, price, qty, side

### Community 66 - "SimStats"
Cohesion: 0.18
Nodes (11): SimStats, cancel_too_late, cancelled, filled_lots, fills, fills_quote_through, fills_trade_at_price, fills_trade_through (+3 more)

### Community 67 - "SimConfig"
Cohesion: 0.33
Nodes (6): FillModel, Conservative, Proportional, SimConfig, latency_ns, model

### Community 68 - "SideState"
Cohesion: 0.24
Nodes (7): Ns, SideState, ever_sent, has, id, last_send, price

### Community 69 - "Event"
Cohesion: 0.20
Nodes (8): Event, id, pad, price, qty, side, ts_ns, type

### Community 70 - "Window"
Cohesion: 0.16
Nodes (11): Item, ts, v, Lag, mids, w, Window, items (+3 more)

### Community 71 - "SimExchange"
Cohesion: 0.15
Nodes (11): SimExchange, ask_traded_, bid_traded_, cfg_, kNever, kUnknownQueue, last_, next_id_ (+3 more)

### Community 72 - "numpy"
Cohesion: 0.31
Nodes (5): hit_rate(), r2_oos(), score(), spearman(), usable()

### Community 73 - "live_engine.cpp"
Cohesion: 0.15
Nodes (4): fill_common(), main(), push_blocking(), usage()

### Community 74 - "order_book.cpp"
Cohesion: 0.12
Nodes (13): Level, head, tail, total, BookConfig, max_orders, min_price, num_levels (+5 more)

### Community 75 - "MarkoutResult"
Cohesion: 0.25
Nodes (8): MarkoutResult, fills, horizon_s, lots, mean_ticks, mean_ticks_buys, mean_ticks_by_lot, mean_ticks_sells

### Community 76 - "signal.cpp"
Cohesion: 0.24
Nodes (7): find_number(), load_signal(), parse_signal(), SignalEngine::set_windows(), test_parse_rejects_missing_fields(), test_parse_sample(), test_real_signal_file_from_the_research_code()

### Community 77 - "Quote"
Cohesion: 0.29
Nodes (6): Quote, live, open, price, queue_ahead, remaining

### Community 78 - "EquityPoint"
Cohesion: 0.33
Nodes (5): EquityPoint, equity_usd, mid_ticks, position_lots, ts

### Community 79 - "View"
Cohesion: 0.33
Nodes (6): View, behind, found, live, queue_ahead, remaining

### Community 80 - "test_signal.cpp"
Cohesion: 0.27
Nodes (9): feed_scenario(), model(), q(), test_long_window_has_no_history_yet_at_130ms(), test_ofi_formula_cases(), test_prediction_is_the_linear_formula(), test_short_window_features_at_130ms(), test_windows_roll_forward_and_boundaries_are_half_open() (+1 more)

### Community 81 - "Fill"
Cohesion: 0.33
Nodes (6): Fill, id, price, qty, side, ts

### Community 84 - "finish"
Cohesion: 0.33
Nodes (6): finish(), main(), main(), main(), main(), main()

### Community 85 - "Kind"
Cohesion: 0.40
Nodes (5): Kind, AddCross, AddRest, Cancel, Market

## Knowledge Gaps
- **446 isolated node(s):** `imbalance`, `microprice`, `mid`, `ask`, `ask_qty` (+441 more)
  These have ≤1 connection - possible missing edges. (Counts symbols only; 716 node(s) total have ≤1 connection when file, concept and rationale nodes are included.)
- **7 thin communities (<3 nodes) omitted from report** — run `graphify query` to explore isolated nodes.

## Suggested Questions
_Questions this graph is uniquely positioned to answer:_

- **Why does `Ns` connect `SideState` to `replay.hpp`, `.deliver`, `test_pnl.cpp`, `SignalEngine`, `SpscQueue`, `test_strategy.cpp`, `SignalModel`, `RiskManager`, `LiveTick`, `MarkoutTracker`, `BacktestConfig`, `TopQuote`, `SimConfig`, `Window`, `SimExchange`, `live_engine.cpp`, `EquityPoint`, `Fill`, `.stats`, `SignalEngine::on_trade`?**
  _High betweenness centrality (0.107) - this node is a cross-community bridge._
- **Are the 6 inferred relationships involving `OrderBook` (e.g. with `test_slots_are_reused()` and `test_wide_book_bitmap()`) actually correct?**
  _`OrderBook` has 6 INFERRED edges - model-reasoned connections that need verification._
- **What connects `imbalance`, `microprice`, `mid` to the rest of the system?**
  _446 weakly-connected nodes found - possible missing edges._
- **Should `ReferenceBook` be split into smaller, more focused modules?**
  _Cohesion score 0.09523809523809523 - nodes in this community are weakly interconnected._
- **Why does `run_events()` connect `run_events` to `.deliver`, `Histogram`, `TopOfBook`, `test_replay.cpp`, `Event`, `event_file.hpp`, `DayResult`, `test_pnl.cpp`, `test_strategy.cpp`, `SignalModel`, `RiskManager`, `EventFile`, `MarkoutTracker`, `BacktestConfig`, `SideState`, `Event`, `SimExchange`, `live_engine.cpp`, `order_book.cpp`, `.stats`?**
  _High betweenness centrality (0.062) - this node is a cross-community bridge._
- **Are the 55 inferred relationships involving `run_events()` (e.g. with `read_top()` and `.record()`) actually correct?**
  _`run_events()` has 55 INFERRED edges - model-reasoned connections that need verification._
- **Should `replay` be split into smaller, more focused modules?**
  _Cohesion score 0.07407407407407407 - nodes in this community are weakly interconnected._