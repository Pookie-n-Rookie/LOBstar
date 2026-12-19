#include "lobstar/backtest.hpp"

#include <cmath>

#include "lobstar/replay.hpp"
#include "lobstar/timing.hpp"

namespace lobstar::mm {

namespace {

TopQuote to_quote(const TopOfBook& t) {
  TopQuote q;
  q.valid = t.has_bid && t.has_ask;
  q.bid = t.bid;
  q.ask = t.ask;
  q.bid_qty = t.bid_qty;
  q.ask_qty = t.ask_qty;
  return q;
}

}  // namespace

DayResult run_events(std::span<const Event> events, const BookConfig& book_cfg, const SignalModel& signal,
                     const BacktestConfig& cfg) {
  DayResult r;
  SimExchange sim(cfg.sim);
  SignalEngine sig(signal);
  Strategy strat(cfg.strategy);
  RiskManager risk(cfg.risk);
  PnlTracker pnl(cfg.pnl);
  MarkoutTracker marks(cfg.markout_horizons_ns);

  std::uint64_t overhead = 0;
  if (cfg.time_decisions) {
    r.cycles_per_ns = timing::calibrate_cycles_per_ns();
    overhead = timing::overhead_cycles();
  }

  bool have_quote = false;
  Ns last_quote_ts = 0, last_equity_ts = 0, prev_ts = 0;
  double abs_pos_time = 0.0, time_total = 0.0;
  bool first = true;
  bool ticked = false;
  Ns last_tick_ts = 0;

  auto drain_fills = [&]() {
    for (const Fill& f : sim.fills()) {
      pnl.on_fill(f);
      marks.on_fill(f);
      if (cfg.keep_fills) r.fills.push_back(f);
    }
    sim.clear_fills();
  };

  auto hook = [&](const Event& ev, const TopOfBook& top, const Features& feat, const OrderBook&) {
    const auto type = static_cast<EventType>(ev.type);
    const bool is_trade = type == EventType::Trade;
    const bool is_quote_end = type == EventType::LevelSet && ev.id != 0;
    if (!is_trade && !is_quote_end) return;  // the middle of an update: ignore

    const Ns ts = ev.ts_ns;
    if (first) {
      r.first_ts_s = static_cast<double>(ts) * 1e-9;
      first = false;
    }
    r.last_ts_s = static_cast<double>(ts) * 1e-9;
    if (prev_ts != 0 && ts > prev_ts && pnl.position_lots() != 0) {
      abs_pos_time += std::abs(static_cast<double>(pnl.position_lots())) * static_cast<double>(ts - prev_ts);
    }
    if (prev_ts != 0 && ts > prev_ts) time_total += static_cast<double>(ts - prev_ts);
    prev_ts = ts;

    sim.deliver(ts, false);  // orders and cancels due strictly before this event see the old market

    if (is_trade) {
      ++r.trade_events;
      const Side aggressor = ev.side == 0 ? Side::Buy : Side::Sell;
      sim.on_trade(ts, aggressor, ev.price, ev.qty);
      sig.on_trade(ts, aggressor, ev.qty);
      sim.deliver(ts, true);
      drain_fills();
      // A long silence in market data means the quotes cannot be trusted.
      if (have_quote && risk.stale(ts, last_quote_ts, true) && (strat.has_bid() || strat.has_ask())) {
        strat.pull_all(ts, sim);
        ++r.stale_pulls;
      }
      return;
    }

    // A complete quote update.
    ++r.quote_updates;
    const TopQuote q = to_quote(top);
    marks.advance(ts, pnl.last_mid());          // fills whose horizon passed are measured against the OLD mid
    sim.on_quote(ts, q);                         // the market may have moved through our orders
    drain_fills();
    if (!q.valid) return;
    have_quote = true;
    last_quote_ts = ts;
    pnl.on_mid(feat.mid);
    sig.on_quote(ts, q);
    sim.deliver(ts, true);
    drain_fills();
    risk.on_equity(pnl.equity_usd());

    if (cfg.equity_sample_ns != 0 && ts >= last_equity_ts + cfg.equity_sample_ns) {
      r.equity_curve.push_back({ts, pnl.equity_usd(), pnl.position_lots(), feat.mid});
      last_equity_ts = ts;
    }

    const bool ready = sig.ready(ts);  // wait for a full window of history before quoting
    if (ready) {
      const std::uint64_t t0 = cfg.time_decisions ? timing::cycles() : 0;
      if (risk.killed()) {
        strat.pull_all(ts, sim);
      } else {
        const double s = cfg.strategy.beta != 0.0 ? sig.predict(ts) : 0.0;
        strat.on_update(ts, q, s, pnl.position_lots(), risk.may_buy(pnl.position_lots()),
                        risk.may_sell(pnl.position_lots()), sim);
      }
      if (cfg.time_decisions) {
        const std::uint64_t dt = timing::cycles() - t0;
        r.decision_cycles.record(timing::sub_sat(dt, overhead));
      }
    }

    if (cfg.on_tick != nullptr && (!ticked || ts >= last_tick_ts + cfg.tick_interval_ns)) {
      ticked = true;
      last_tick_ts = ts;
      auto quote_of = [&](OrderId id, bool has) {
        LiveTick::Quote o{false, false, 0, 0, 0};
        if (!has) return o;
        const SimExchange::View v = sim.view(id);
        if (!v.found) return o;
        o.open = true;
        o.live = v.live;
        o.queue_ahead = v.queue_ahead;
        o.remaining = v.remaining;
        return o;
      };
      LiveTick t{};
      t.ts = ts;
      t.top = q;
      t.mid_ticks = feat.mid;
      t.signal_ticks = ready ? sig.predict(ts) : 0.0;
      t.signal_ready = ready;
      t.killed = risk.killed();
      t.position_lots = pnl.position_lots();
      t.spread_usd = pnl.spread_usd();
      t.inventory_usd = pnl.inventory_usd();
      t.fees_usd = pnl.fees_usd();
      t.equity_usd = pnl.equity_usd();
      t.bid = quote_of(strat.bid_id(), strat.has_bid());
      t.ask = quote_of(strat.ask_id(), strat.has_ask());
      t.bid.price = strat.bid_price();
      t.ask.price = strat.ask_price();
      t.quote_updates = r.quote_updates;
      t.trade_events = r.trade_events;
      t.fills = sim.stats().fills;
      t.fill_log = &r.fills;
      t.decision_cycles = &r.decision_cycles;
      t.cycles_per_ns = r.cycles_per_ns;
      cfg.on_tick(cfg.tick_ctx, t);
    }
  };

  OrderBook book(book_cfg);
  const ReplayStats st = replay<false>(events, book, book_cfg.min_price, cfg.replay, hook);
  r.events = st.events;

  // Score.
  r.strategy = strat.counters();
  r.sim = sim.stats();
  r.bought_lots = pnl.bought_lots();
  r.sold_lots = pnl.sold_lots();
  r.spread_usd = pnl.spread_usd();
  r.inventory_usd = pnl.inventory_usd();
  r.fees_usd = pnl.fees_usd();
  r.equity_usd = pnl.equity_usd();
  r.max_drawdown_usd = pnl.max_drawdown_usd();
  r.final_position_lots = pnl.position_lots();
  r.max_abs_position_lots = pnl.max_abs_position_lots();
  r.mean_abs_position_lots = time_total > 0.0 ? abs_pos_time / time_total : 0.0;
  r.kill_switch = risk.killed();
  const TopOfBook last_top = read_top(book);
  if (last_top.has_bid && last_top.has_ask) {
    r.liquidation_cost_usd = pnl.liquidation_cost_usd(last_top.bid, last_top.ask);
  }
  r.equity_after_liquidation_usd = r.equity_usd - r.liquidation_cost_usd;
  for (std::size_t h = 0; h < marks.horizons(); ++h) {
    r.markouts.push_back({static_cast<double>(marks.horizon_ns(h)) * 1e-9, marks.count(h), marks.mean_ticks(h),
                          marks.mean_ticks_side(h, Side::Buy), marks.mean_ticks_side(h, Side::Sell),
                          marks.mean_ticks_by_lot(h), marks.lots(h)});
  }
  return r;
}

DayResult run_day(const EventFile& file, const SignalModel& signal, const BacktestConfig& cfg) {
  const FileHeader& h = file.header();
  return run_events(file.events(), book_config_of(h), signal, cfg);
}

}  // namespace lobstar::mm
