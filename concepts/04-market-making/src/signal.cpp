#include "lobstar/signal.hpp"

#include <cstdlib>
#include <fstream>
#include <sstream>

namespace lobstar::mm {

namespace {

// Find "key": <number> at or after `from`. Returns false if the key is absent.
bool find_number(const std::string& text, const std::string& key, std::size_t from, std::size_t to, double& out) {
  const std::string needle = "\"" + key + "\"";
  std::size_t p = text.find(needle, from);
  if (p == std::string::npos || p >= to) return false;
  p = text.find(':', p + needle.size());
  if (p == std::string::npos || p >= to) return false;
  const char* start = text.c_str() + p + 1;
  char* end = nullptr;
  const double v = std::strtod(start, &end);
  if (end == start) return false;
  out = v;
  return true;
}

}  // namespace

bool parse_signal(const std::string& t, SignalModel& m, std::string* err) {
  auto fail = [&](const char* what) {
    if (err) *err = std::string("signal.json: missing or invalid field: ") + what;
    return false;
  };
  const std::size_t all = t.size();
  double v = 0;
  if (!find_number(t, "intercept", 0, all, m.intercept)) return fail("intercept");
  if (!find_number(t, "horizon_s", 0, all, m.horizon_s)) return fail("horizon_s");
  if (!find_number(t, "grid_ms", 0, all, v)) return fail("grid_ms");
  m.short_window_ns = static_cast<Ns>(v * 1e6);
  if (!find_number(t, "long_window_s", 0, all, v)) return fail("long_window_s");
  m.long_window_ns = static_cast<Ns>(v * 1e9);
  if (m.short_window_ns == 0 || m.long_window_ns < m.short_window_ns) return fail("window lengths");

  const std::size_t c0 = t.find("\"coefficients\"");
  if (c0 == std::string::npos) return fail("coefficients");
  const std::size_t open = t.find('{', c0);
  const std::size_t close = t.find('}', open);
  if (open == std::string::npos || close == std::string::npos) return fail("coefficients");
  auto coef = [&](const char* name, double& dst) {
    double x = 0;
    dst = find_number(t, name, open, close, x) ? x : 0.0;  // a feature the model does not use has weight 0
  };
  coef("ofi", m.c_ofi);
  coef("imbalance", m.c_imbalance);
  coef("trade_flow", m.c_trade_flow);
  coef("past_ret", m.c_past_ret);
  coef("ofi_w", m.c_ofi_w);
  coef("trade_flow_w", m.c_trade_flow_w);
  coef("past_ret_w", m.c_past_ret_w);
  return true;
}

bool load_signal(const std::string& path, SignalModel& out, std::string* err) {
  std::ifstream f(path);
  if (!f) {
    if (err) *err = "cannot open " + path;
    return false;
  }
  std::ostringstream ss;
  ss << f.rdbuf();
  return parse_signal(ss.str(), out, err);
}

void SignalEngine::set_windows() {
  ofi_s_.w = flow_s_.w = lag_s_.w = m_.short_window_ns;
  ofi_l_.w = flow_l_.w = lag_l_.w = m_.long_window_ns;
  windows_set_ = true;
}

void SignalEngine::on_quote(Ns ts, const TopQuote& q) {
  if (!windows_set_) set_windows();
  if (!q.valid) return;
  if (!have_first_) {
    have_first_ = true;
    first_ts_ = ts;
  }
  double e = 0.0;
  if (have_prev_) {
    const double qb = static_cast<double>(q.bid_qty), qb0 = static_cast<double>(prev_.bid_qty);
    const double qa = static_cast<double>(q.ask_qty), qa0 = static_cast<double>(prev_.ask_qty);
    e = (q.bid >= prev_.bid ? qb : 0.0) - (q.bid <= prev_.bid ? qb0 : 0.0) - (q.ask <= prev_.ask ? qa : 0.0) +
        (q.ask >= prev_.ask ? qa0 : 0.0);
  }
  ofi_s_.push(ts, e);
  ofi_l_.push(ts, e);
  cur_mid_ = 0.5 * (static_cast<double>(q.bid) + static_cast<double>(q.ask));
  lag_s_.mids.push_back({ts, cur_mid_});
  lag_l_.mids.push_back({ts, cur_mid_});
  prev_ = q;
  cur_ = q;
  have_prev_ = true;
}

void SignalEngine::on_trade(Ns ts, Side aggressor, Qty qty) {
  if (!windows_set_) set_windows();
  const double signed_qty = (aggressor == Side::Buy ? 1.0 : -1.0) * static_cast<double>(qty);
  flow_s_.push(ts, signed_qty);
  flow_l_.push(ts, signed_qty);
}

SignalFeatures SignalEngine::features(Ns ts) {
  if (!windows_set_) set_windows();
  SignalFeatures f;
  if (!have_prev_) return f;
  const double bq = static_cast<double>(cur_.bid_qty), aq = static_cast<double>(cur_.ask_qty);
  f.imbalance = (bq + aq) > 0.0 ? (bq - aq) / (bq + aq) : 0.0;
  f.ofi = ofi_s_.at(ts);
  f.ofi_w = ofi_l_.at(ts);
  f.trade_flow = flow_s_.at(ts);
  f.trade_flow_w = flow_l_.at(ts);
  f.past_ret = cur_mid_ - lag_s_.at(ts, cur_mid_);
  f.past_ret_w = cur_mid_ - lag_l_.at(ts, cur_mid_);
  return f;
}

}  // namespace lobstar::mm
