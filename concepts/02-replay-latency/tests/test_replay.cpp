// Replay engine, level-2 adapter, determinism, timing helpers.

#include <algorithm>
#include <cstdio>
#include <vector>

#include "lobstar/event_gen.hpp"
#include "lobstar/replay.hpp"
#include "lobstar/timing.hpp"
#include "reference_book.hpp"  // from concept 01: the simple oracle book

using namespace lobstar;

static int g_failures = 0;
#define CHECK(cond)                                                 \
  do {                                                              \
    if (!(cond)) {                                                  \
      std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                 \
    }                                                               \
  } while (0)

static Event ev(std::uint64_t ts, EventType t, OrderId id, Side s, Price p, Qty q) {
  Event e{};
  e.ts_ns = ts;
  e.id = id;
  e.price = p;
  e.qty = q;
  e.type = static_cast<std::uint8_t>(t);
  e.side = s == Side::Buy ? 0 : 1;
  return e;
}

static const BookConfig kCfg{100, 200, 64};

// ---- timing helpers --------------------------------------------------------

static void test_timing_sanity() {
  const double cpn = timing::calibrate_cycles_per_ns(0.05);
  CHECK(cpn > 0.3 && cpn < 10.0);
  const std::uint64_t ov = timing::overhead_cycles(20000);
  CHECK(ov > 0 && ov < 2000);
  const std::uint64_t a = timing::cycles();
  const std::uint64_t b = timing::cycles();
  CHECK(b >= a);
  CHECK(timing::sub_sat(5, 9) == 0);
  CHECK(timing::sub_sat(9, 5) == 4);
}

// ---- a small hand-checked stream ------------------------------------------

static void test_hand_built_stream() {
  std::vector<Event> s;
  s.push_back(ev(1000, EventType::Add, 1, Side::Sell, 150, 10));
  s.push_back(ev(2000, EventType::Add, 2, Side::Buy, 149, 5));
  s.push_back(ev(3000, EventType::Add, 3, Side::Buy, 150, 4));    // crosses: 4 trade at 150
  s.push_back(ev(4000, EventType::Market, 4, Side::Sell, 0, 3));  // hits bid 149: 3 trade
  s.push_back(ev(5000, EventType::Cancel, 1, Side::Buy, 0, 0));   // removes the remaining 6 at 150
  Event bad_type = ev(6000, EventType::Add, 5, Side::Buy, 120, 1);
  bad_type.type = 99;
  s.push_back(bad_type);
  Event bad_side = ev(7000, EventType::Add, 6, Side::Buy, 120, 1);
  bad_side.side = 7;
  s.push_back(bad_side);
  s.push_back(ev(8000, EventType::Trade, 0, Side::Buy, 150, 4));   // information only
  s.push_back(ev(9000, EventType::Cancel, 777, Side::Buy, 0, 0));  // unknown id: rejected
  s.push_back(ev(9100, EventType::Add, 20, Side::Buy, 130, 3));
  // A cancel only needs the id. Stray price and quantity fields in the record must be ignored.
  s.push_back(ev(9200, EventType::Cancel, 20, Side::Buy, 120, 5));
  s.push_back(ev(9500, EventType::Add, 1, Side::Buy, 140, 7));     // id 1 is free again: rests

  OrderBook book(kCfg);
  const ReplayStats st = replay<false>(s, book, kCfg.min_price, ReplayOptions{});
  CHECK(st.events == 12);
  CHECK(st.malformed == 2);
  CHECK(st.trade_events == 1);
  CHECK(st.rejected == 1);
  CHECK(st.trades == 2);
  CHECK(st.applied_ok == 9);  // 4 adds + market + 2 cancels + trade record + ...
  CHECK(book.qty_at(Side::Buy, 130) == 0);
  CHECK(book.qty_at(Side::Buy, 120) == 0);  // the stray fields did not create an order
  CHECK(book.order_count() == 2);
  CHECK(book.best_bid() == 149);  // order 2 has 2 left at 149 (5 - 3), and 140 below it
  CHECK(book.qty_at(Side::Buy, 149) == 2);
  CHECK(book.qty_at(Side::Buy, 140) == 7);
  CHECK(!book.best_ask().has_value());
  std::string why;
  CHECK(book.validate(&why));
}

// ---- level-2 adapter -------------------------------------------------------

static void test_adapter_basic() {
  OrderBook book(kCfg);
  LevelAdapter ad(book, kCfg.min_price);

  CHECK(ad.set_level(Side::Buy, 140, 10) == Status::Ok);
  CHECK(ad.set_level(Side::Sell, 150, 6) == Status::Ok);
  CHECK(book.qty_at(Side::Buy, 140) == 10);
  CHECK(book.best_bid() == 140 && book.best_ask() == 150);

  CHECK(ad.set_level(Side::Buy, 140, 4) == Status::Ok);  // shrink
  CHECK(book.qty_at(Side::Buy, 140) == 4);
  CHECK(ad.set_level(Side::Buy, 140, 25) == Status::Ok);  // grow
  CHECK(book.qty_at(Side::Buy, 140) == 25);
  CHECK(book.order_count() == 2);  // still exactly one synthetic order per level

  CHECK(ad.set_level(Side::Buy, 140, 25) == Status::Ok);  // no change
  CHECK(ad.set_level(Side::Buy, 140, 0) == Status::Ok);   // remove
  CHECK(!book.best_bid().has_value());
  CHECK(ad.set_level(Side::Buy, 140, 0) == Status::Ok);   // removing an empty level is fine
  CHECK(ad.set_level(Side::Buy, 5, 3) == Status::PriceOutOfRange);
  CHECK(book.trades().empty());
  std::string why;
  CHECK(book.validate(&why));
}

static void test_adapter_never_trades_on_crossing_update() {
  OrderBook book(kCfg);
  LevelAdapter ad(book, kCfg.min_price);
  ad.set_level(Side::Sell, 150, 6);
  ad.set_level(Side::Sell, 152, 6);
  ad.set_level(Side::Sell, 160, 6);
  // A bid arrives at 152: the feed has deleted the asks at 150 and 152 (updates not yet seen).
  CHECK(ad.set_level(Side::Buy, 152, 9) == Status::Ok);
  CHECK(book.trades().empty());
  CHECK(book.best_bid() == 152);
  CHECK(book.best_ask() == 160);
  CHECK(book.qty_at(Side::Sell, 150) == 0);
  CHECK(book.qty_at(Side::Sell, 152) == 0);
  // And the other way round.
  CHECK(ad.set_level(Side::Sell, 150, 3) == Status::Ok);
  CHECK(book.trades().empty());
  CHECK(book.best_bid() != 152);
  std::string why;
  CHECK(book.validate(&why));
}

// ---- replay against the reference book ------------------------------------

static void apply_to_reference(test::ReferenceBook& ref, const Event& e) {
  const Side side = e.side == 0 ? Side::Buy : Side::Sell;
  switch (static_cast<EventType>(e.type)) {
    case EventType::Add: ref.add_limit(e.id, side, e.price, e.qty); break;
    case EventType::Cancel: ref.cancel(e.id); break;
    case EventType::Modify: ref.modify(e.id, e.qty, e.price); break;
    case EventType::Market: ref.add_market(e.id, side, e.qty); break;
    default: break;
  }
}

static void test_replay_matches_reference_book() {
  const GeneratedStream g = generate_l3(200000, 21);
  const BookConfig cfg = book_config_of(g.header);

  OrderBook book(cfg);
  const ReplayStats st = replay<false>(g.events, book, cfg.min_price, ReplayOptions{});

  test::ReferenceBook ref(cfg);
  std::uint64_t hash = 0, trades = 0;
  for (const Event& e : g.events) {
    ref.clear_trades();
    apply_to_reference(ref, e);
    for (const Trade& t : ref.trades()) {
      hash = detail::mix(hash, t.resting_id);
      hash = detail::mix(hash, t.aggressor_id);
      hash = detail::mix(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(t.price)));
      hash = detail::mix(hash, t.qty);
    }
    trades += ref.trades().size();
  }
  CHECK(st.trades == trades);
  CHECK(st.trades > 1000);  // the stream really does trade
  CHECK(st.trade_hash == hash);
  CHECK(book.dump() == ref.dump());
  CHECK(st.rejected == 0);  // the generator only emits valid operations
  std::string why;
  CHECK(book.validate(&why));
}

static void test_level2_replay_reproduces_the_feed_state() {
  const GeneratedStream g = generate_l2(100000, 5);
  const BookConfig cfg = book_config_of(g.header);

  // What the feed says the book looks like, computed independently.
  std::vector<Qty> bid(cfg.num_levels, 0), ask(cfg.num_levels, 0);
  for (const Event& e : g.events) {
    if (static_cast<EventType>(e.type) != EventType::LevelSet) continue;
    (e.side == 0 ? bid : ask)[static_cast<std::size_t>(e.price - cfg.min_price)] = e.qty;
  }

  OrderBook book(cfg);
  const ReplayStats st = replay<false>(g.events, book, cfg.min_price, ReplayOptions{});
  CHECK(st.trades == 0);
  CHECK(st.rejected == 0);
  CHECK(st.trade_events > 1000);
  bool all_equal = true;
  for (std::uint32_t i = 0; i < cfg.num_levels; ++i) {
    const Price p = cfg.min_price + static_cast<Price>(i);
    if (book.qty_at(Side::Buy, p) != bid[i] || book.qty_at(Side::Sell, p) != ask[i]) all_equal = false;
  }
  CHECK(all_equal);
  std::string why;
  CHECK(book.validate(&why));
}

static void test_replay_is_deterministic() {
  const GeneratedStream g = generate_l3(100000, 8);
  const BookConfig cfg = book_config_of(g.header);
  OrderBook a(cfg), b(cfg);
  const ReplayStats sa = replay<false>(g.events, a, cfg.min_price, ReplayOptions{});
  ReplayOptions timed;
  timed.overhead_cycles = 30;
  const ReplayStats sb = replay<true>(g.events, b, cfg.min_price, timed);  // timing must not change results
  CHECK(sa.trade_hash == sb.trade_hash);
  CHECK(sa.trades == sb.trades);
  CHECK(sa.applied_ok == sb.applied_ok);
  CHECK(a.dump() == b.dump());
  CHECK(sb.apply.count() == g.events.size());
  CHECK(sb.total.count() == g.events.size());
}

static void test_hook_sees_every_event_and_book_state() {
  const GeneratedStream g = generate_l3(20000, 4);
  const BookConfig cfg = book_config_of(g.header);
  OrderBook book(cfg);
  std::uint64_t calls = 0;
  bool consistent = true;
  replay<false>(g.events, book, cfg.min_price, ReplayOptions{},
                [&](const Event&, const TopOfBook& top, const Features& f, const OrderBook& b) {
                  ++calls;
                  if (top.has_bid != b.best_bid().has_value()) consistent = false;
                  if (top.has_ask != b.best_ask().has_value()) consistent = false;
                  if (top.has_bid && top.has_ask) {
                    if (top.bid >= top.ask) consistent = false;
                    if (f.microprice < static_cast<double>(top.bid) - 1e-9 ||
                        f.microprice > static_cast<double>(top.ask) + 1e-9) consistent = false;
                    if (f.imbalance < -1.0 || f.imbalance > 1.0) consistent = false;
                  }
                });
  CHECK(calls == g.events.size());
  CHECK(consistent);
}

static void test_features_math() {
  // bid 100 x 30, ask 102 x 10: microprice leans toward the thin ask side.
  TopOfBook t{true, true, 100, 102, 30, 10};
  const Features f = compute_features(t);
  CHECK(f.mid == 101.0);
  CHECK(f.imbalance == 0.5);                     // (30 - 10) / 40
  CHECK(f.microprice == (100.0 * 10 + 102.0 * 30) / 40.0);  // 101.5
  CHECK(f.microprice > f.mid);
  TopOfBook one_sided{true, false, 100, 0, 5, 0};
  CHECK(compute_features(one_sided).mid == 0.0);
}

// ---- pacing ---------------------------------------------------------------

static void test_scaled_mode_waits() {
  std::vector<Event> s;
  for (int i = 0; i < 41; ++i) {
    s.push_back(ev(1'000'000'000ULL + static_cast<std::uint64_t>(i) * 1'000'000ULL, EventType::Add,
                   static_cast<OrderId>(i + 1), Side::Buy, 100 + (i % 50), 1));
  }
  ReplayOptions opt;
  opt.mode = ClockMode::Scaled;
  opt.speed = 10.0;  // 40 ms of recorded time becomes about 4 ms
  OrderBook book(kCfg);
  const ReplayStats st = replay<false>(s, book, kCfg.min_price, opt);
  // The last event is scheduled at 40 ms / 10 = 4 ms after the start, and the loop waits for
  // exactly that, so it cannot finish sooner.
  CHECK(st.wall_seconds >= 0.004);
  CHECK(st.wall_seconds < 0.5);      // and does not hang
  CHECK(st.applied_ok == 41);
}

int main() {
  struct T {
    const char* name;
    void (*fn)();
  };
  const T tests[] = {
      {"timing_sanity", test_timing_sanity},
      {"hand_built_stream", test_hand_built_stream},
      {"adapter_basic", test_adapter_basic},
      {"adapter_never_trades_on_crossing", test_adapter_never_trades_on_crossing_update},
      {"replay_matches_reference_book", test_replay_matches_reference_book},
      {"level2_replay_reproduces_feed", test_level2_replay_reproduces_the_feed_state},
      {"replay_is_deterministic", test_replay_is_deterministic},
      {"hook_sees_every_event", test_hook_sees_every_event_and_book_state},
      {"features_math", test_features_math},
      {"scaled_mode_waits", test_scaled_mode_waits},
  };
  for (const T& t : tests) {
    const int before = g_failures;
    t.fn();
    std::printf("%-38s %s\n", t.name, g_failures == before ? "ok" : "FAILED");
  }
  std::printf("\n%s (%d failed checks)\n", g_failures == 0 ? "ALL PASSED" : "FAILURES", g_failures);
  return g_failures == 0 ? 0 : 1;
}
