// mm_backtest: run the market maker over one or more event files and report the result.
//
//   mm_backtest <signal.json> <day.lobev> [more days...] [options]
//
//   --beta X            weight on the signal (0 = ignore the signal)        default 1
//   --half-spread X     half spread we ask for, ticks                        default 0.5
//   --skew X            ticks the reservation price moves at full inventory  default 2
//   --tolerance X       pull a quote if the model price is this many ticks worse than the touch   default 1
//   --qty-lots N        order size in lots (1 lot = 0.001 BTC)               default 10
//   --max-pos-lots N    position limit in lots                               default 100
//   --interval-ms N     minimum time between new or replaced quotes          default 100
//   --latency-ms X      one-way delay for orders and cancels                 default 0
//   --fee-bps X         maker fee in basis points (negative = rebate)        default 0
//   --taker-fee-bps X   fee used when liquidating the final position         default 0
//   --model M           conservative | proportional                          default conservative
//   --max-loss-usd X    kill switch                                          default off
//   --stale-ms N        pull quotes if no quote update for this long         default 2000
//   --markouts LIST     markout horizons in seconds, comma separated      default 0.1,1,10
//   --time-decisions    measure the strategy step per update
//   --curve             include the equity curve in the JSON
//   --out FILE          write JSON here (default: print a summary only)
//
// Every day starts flat with fresh state; days are independent.

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "lobstar/backtest.hpp"

using namespace lobstar;
using namespace lobstar::mm;

namespace {

struct Cli {
  std::string signal_path;
  std::vector<std::string> days;
  BacktestConfig cfg;
  std::string out;
  bool curve = false;
};

[[noreturn]] void usage(const char* why) {
  std::fprintf(stderr, "error: %s\nusage: mm_backtest <signal.json> <day.lobev> [more days] [options]  (see the header of tools/mm_backtest.cpp)\n", why);
  std::exit(2);
}

Cli parse(int argc, char** argv) {
  Cli c;
  c.cfg.strategy.beta = 1.0;
  int positional = 0;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    auto num = [&]() -> double {
      if (i + 1 >= argc) usage(("missing value for " + a).c_str());
      char* end = nullptr;
      const double v = std::strtod(argv[++i], &end);
      if (end == argv[i] || *end != '\0') usage(("bad number for " + a).c_str());
      return v;
    };
    if (a == "--beta") c.cfg.strategy.beta = num();
    else if (a == "--half-spread") c.cfg.strategy.half_spread_ticks = num();
    else if (a == "--skew") c.cfg.strategy.skew_ticks = num();
    else if (a == "--tolerance") c.cfg.strategy.pull_tolerance_ticks = num();
    else if (a == "--qty-lots") c.cfg.strategy.order_qty = static_cast<Qty>(num());
    else if (a == "--max-pos-lots") {
      c.cfg.strategy.max_position_lots = static_cast<std::int64_t>(num());
      c.cfg.risk.max_position_lots = c.cfg.strategy.max_position_lots;
    } else if (a == "--interval-ms") c.cfg.strategy.requote_interval_ns = static_cast<Ns>(num() * 1e6);
    else if (a == "--latency-ms") c.cfg.sim.latency_ns = static_cast<Ns>(num() * 1e6);
    else if (a == "--fee-bps") c.cfg.pnl.maker_fee_bps = num();
    else if (a == "--taker-fee-bps") c.cfg.pnl.taker_fee_bps = num();
    else if (a == "--max-loss-usd") c.cfg.risk.max_loss_usd = num();
    else if (a == "--stale-ms") c.cfg.risk.stale_after_ns = static_cast<Ns>(num() * 1e6);
    else if (a == "--model") {
      if (i + 1 >= argc) usage("missing value for --model");
      const std::string m = argv[++i];
      if (m == "conservative") c.cfg.sim.model = FillModel::Conservative;
      else if (m == "proportional") c.cfg.sim.model = FillModel::Proportional;
      else usage("--model must be conservative or proportional");
    } else if (a == "--markouts") {  // comma separated seconds, e.g. 0.1,1,10,60
      if (i + 1 >= argc) usage("missing value for --markouts");
      c.cfg.markout_horizons_ns.clear();
      const std::string list = argv[++i];
      std::size_t pos = 0;
      while (pos <= list.size()) {
        const std::size_t comma = list.find(',', pos);
        const std::string tok = list.substr(pos, comma == std::string::npos ? std::string::npos : comma - pos);
        char* end = nullptr;
        const double s = std::strtod(tok.c_str(), &end);
        if (tok.empty() || end == tok.c_str() || *end != '\0' || s <= 0.0) usage("bad --markouts list");
        c.cfg.markout_horizons_ns.push_back(static_cast<Ns>(s * 1e9));
        if (comma == std::string::npos) break;
        pos = comma + 1;
      }
    } else if (a == "--time-decisions") c.cfg.time_decisions = true;
    else if (a == "--curve") c.curve = true;
    else if (a == "--out") {
      if (i + 1 >= argc) usage("missing value for --out");
      c.out = argv[++i];
    } else if (!a.empty() && a[0] == '-') usage(("unknown option " + a).c_str());
    else if (positional++ == 0) c.signal_path = a;
    else c.days.push_back(a);
  }
  if (c.signal_path.empty() || c.days.empty()) usage("need a signal file and at least one event file");
  if (!c.curve) c.cfg.equity_sample_ns = 0;
  return c;
}

void json_day(std::FILE* f, const std::string& name, const DayResult& r, const Cli& c, bool last) {
  const double lot = c.cfg.pnl.lot_btc;
  std::fprintf(f, "    {\n      \"file\": \"%s\",\n", name.c_str());
  std::fprintf(f, "      \"events\": %llu, \"quote_updates\": %llu, \"trade_events\": %llu,\n",
               (unsigned long long)r.events, (unsigned long long)r.quote_updates, (unsigned long long)r.trade_events);
  std::fprintf(f, "      \"orders_sent\": %llu, \"cancels_sent\": %llu, \"strategy_updates\": %llu,\n",
               (unsigned long long)r.strategy.orders_sent, (unsigned long long)r.strategy.cancels_sent,
               (unsigned long long)r.strategy.updates);
  std::fprintf(f, "      \"bid_pulled_by_signal\": %llu, \"ask_pulled_by_signal\": %llu, \"stale_pulls\": %llu,\n",
               (unsigned long long)r.strategy.bid_pulled_by_signal, (unsigned long long)r.strategy.ask_pulled_by_signal,
               (unsigned long long)r.stale_pulls);
  std::fprintf(f, "      \"rejected_crossing\": %llu, \"cancelled\": %llu, \"cancel_too_late\": %llu,\n",
               (unsigned long long)r.sim.rejected_crossing, (unsigned long long)r.sim.cancelled,
               (unsigned long long)r.sim.cancel_too_late);
  std::fprintf(f, "      \"fills\": %llu, \"bought_btc\": %.4f, \"sold_btc\": %.4f,\n", (unsigned long long)r.sim.fills,
               static_cast<double>(r.bought_lots) * lot, static_cast<double>(r.sold_lots) * lot);
  std::fprintf(f, "      \"fills_trade_at_price\": %llu, \"fills_trade_through\": %llu, \"fills_quote_through\": %llu,\n",
               (unsigned long long)r.sim.fills_trade_at_price, (unsigned long long)r.sim.fills_trade_through,
               (unsigned long long)r.sim.fills_quote_through);
  std::fprintf(f, "      \"spread_usd\": %.4f, \"inventory_usd\": %.4f, \"fees_usd\": %.4f, \"equity_usd\": %.4f,\n",
               r.spread_usd, r.inventory_usd, r.fees_usd, r.equity_usd);
  std::fprintf(f, "      \"liquidation_cost_usd\": %.4f, \"equity_after_liquidation_usd\": %.4f, \"max_drawdown_usd\": %.4f,\n",
               r.liquidation_cost_usd, r.equity_after_liquidation_usd, r.max_drawdown_usd);
  std::fprintf(f, "      \"final_position_btc\": %.4f, \"max_abs_position_btc\": %.4f, \"mean_abs_position_btc\": %.4f,\n",
               static_cast<double>(r.final_position_lots) * lot, static_cast<double>(r.max_abs_position_lots) * lot,
               r.mean_abs_position_lots * lot);
  std::fprintf(f, "      \"kill_switch\": %s, \"duration_s\": %.1f,\n", r.kill_switch ? "true" : "false",
               r.last_ts_s - r.first_ts_s);
  std::fprintf(f, "      \"markouts\": [");
  for (std::size_t i = 0; i < r.markouts.size(); ++i) {
    const auto& m = r.markouts[i];
    std::fprintf(f, "%s{\"horizon_s\": %g, \"fills\": %llu, \"mean_ticks\": %.4f, \"buys\": %.4f, \"sells\": %.4f, "
                    "\"mean_ticks_by_lot\": %.4f, \"lots\": %llu}",
                 i ? ", " : "", m.horizon_s, (unsigned long long)m.fills, m.mean_ticks, m.mean_ticks_buys,
                 m.mean_ticks_sells, m.mean_ticks_by_lot, (unsigned long long)m.lots);
  }
  std::fprintf(f, "]");
  if (c.cfg.time_decisions && r.decision_cycles.count() > 0 && r.cycles_per_ns > 0) {
    auto ns = [&](double p) { return static_cast<double>(r.decision_cycles.percentile(p)) / r.cycles_per_ns; };
    std::fprintf(f, ",\n      \"decision_ns\": {\"samples\": %llu, \"p50\": %.1f, \"p90\": %.1f, \"p99\": %.1f, \"p999\": %.1f, \"max\": %.1f}",
                 (unsigned long long)r.decision_cycles.count(), ns(50), ns(90), ns(99), ns(99.9), ns(100));
  }
  if (c.curve) {
    std::fprintf(f, ",\n      \"equity_curve\": [");
    for (std::size_t i = 0; i < r.equity_curve.size(); ++i) {
      const auto& p = r.equity_curve[i];
      std::fprintf(f, "%s[%.0f, %.3f, %.3f]", i ? "," : "", static_cast<double>(p.ts) * 1e-9, p.equity_usd,
                   static_cast<double>(p.position_lots) * lot);
    }
    std::fprintf(f, "]");
  }
  std::fprintf(f, "\n    }%s\n", last ? "" : ",");
}

}  // namespace

int main(int argc, char** argv) {
  Cli c = parse(argc, argv);
  SignalModel signal;
  std::string err;
  if (!load_signal(c.signal_path, signal, &err)) {
    std::fprintf(stderr, "error: %s\n", err.c_str());
    return 1;
  }

  std::vector<DayResult> results;
  std::printf("%-34s %9s %7s %9s %9s %9s %9s %8s\n", "day", "fills", "pos.btc", "spread$", "invent.$", "fees$", "equity$", "maxDD$");
  for (const std::string& path : c.days) {
    std::string e;
    const auto file = EventFile::open(path, &e);
    if (!file) {
      std::fprintf(stderr, "error: %s: %s\n", path.c_str(), e.c_str());
      return 1;
    }
    DayResult r = run_day(*file, signal, c.cfg);
    const std::string base = path.substr(path.find_last_of("/\\") == std::string::npos ? 0 : path.find_last_of("/\\") + 1);
    std::printf("%-34s %9llu %7.3f %9.2f %9.2f %9.2f %9.2f %8.2f\n", base.c_str(), (unsigned long long)r.sim.fills,
                static_cast<double>(r.final_position_lots) * c.cfg.pnl.lot_btc, r.spread_usd, r.inventory_usd,
                r.fees_usd, r.equity_usd, r.max_drawdown_usd);
    results.push_back(std::move(r));
  }

  if (!c.out.empty()) {
    std::FILE* f = std::fopen(c.out.c_str(), "w");
    if (!f) {
      std::perror("open output");
      return 1;
    }
    const auto& s = c.cfg.strategy;
    std::fprintf(f, "{\n  \"config\": {\"beta\": %g, \"half_spread_ticks\": %g, \"skew_ticks\": %g, \"pull_tolerance_ticks\": %g, "
                    "\"order_qty_lots\": %u, \"max_position_lots\": %lld, \"requote_interval_ms\": %g, \"latency_ms\": %g, "
                    "\"maker_fee_bps\": %g, \"taker_fee_bps\": %g, \"fill_model\": \"%s\", \"signal_horizon_s\": %g},\n",
                 s.beta, s.half_spread_ticks, s.skew_ticks, s.pull_tolerance_ticks, s.order_qty,
                 (long long)s.max_position_lots, static_cast<double>(s.requote_interval_ns) * 1e-6,
                 static_cast<double>(c.cfg.sim.latency_ns) * 1e-6, c.cfg.pnl.maker_fee_bps, c.cfg.pnl.taker_fee_bps,
                 c.cfg.sim.model == FillModel::Conservative ? "conservative" : "proportional", signal.horizon_s);
    std::fprintf(f, "  \"days\": [\n");
    for (std::size_t i = 0; i < results.size(); ++i) {
      const std::string& p = c.days[i];
      const std::size_t cut = p.find_last_of("/\\");
      json_day(f, p.substr(cut == std::string::npos ? 0 : cut + 1), results[i], c, i + 1 == results.size());
    }
    std::fprintf(f, "  ]\n}\n");
    std::fclose(f);
  }
  return 0;
}
