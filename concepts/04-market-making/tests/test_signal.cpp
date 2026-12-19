// The streaming signal: window sums, lagged mid, the linear formula, and reading signal.json.
// The scenario is worked out by hand in the comments (times in milliseconds).

#include <fstream>
#include <sstream>

#include "check.hpp"
#include "lobstar/signal.hpp"

using namespace lobstar;
using namespace lobstar::mm;

static constexpr Ns ms = 1'000'000;

static TopQuote q(Price bid, std::uint64_t bq, Price ask, std::uint64_t aq) {
  TopQuote t;
  t.valid = true;
  t.bid = bid;
  t.bid_qty = bq;
  t.ask = ask;
  t.ask_qty = aq;
  return t;
}

static SignalModel model() {
  SignalModel m;
  m.intercept = 0.5;
  m.short_window_ns = 100 * ms;
  m.long_window_ns = 1000 * ms;
  m.c_imbalance = 2.0;
  m.c_ofi = 0.01;
  m.c_trade_flow = 0.1;
  m.c_past_ret = -0.5;
  m.c_ofi_w = 0.001;
  m.c_trade_flow_w = 0.02;
  m.c_past_ret_w = 0.3;
  return m;
}

static void feed_scenario(SignalEngine& s) {
  s.on_quote(0, q(100, 10, 101, 10));          // first update: OFI 0, mid 100.5
  s.on_quote(50 * ms, q(100, 15, 101, 10));    // bid grew 10 -> 15 at the same price: +15 - 10 = +5 ; ask unchanged: 0
  s.on_trade(60 * ms, Side::Buy, 3);           // +3
  s.on_quote(120 * ms, q(101, 5, 102, 6));     // bid up: +5 ; ask up: +10 (old ask size left) -> +15 ; mid 101.5
  s.on_trade(130 * ms, Side::Sell, 2);         // -2
}

static void test_ofi_formula_cases() {
  SignalEngine s(model());
  s.on_quote(0, q(100, 6, 101, 5));
  s.on_quote(1 * ms, q(100, 9, 101, 5));       // +9 - 6 = +3
  CHECK_NEAR(s.features(1 * ms).ofi_w, 3.0, 1e-12);
  s.on_quote(2 * ms, q(99, 4, 101, 5));        // bid fell: -(old bid size 9) = -9
  CHECK_NEAR(s.features(2 * ms).ofi_w, 3.0 - 9.0, 1e-12);
  s.on_quote(3 * ms, q(99, 4, 100, 7));        // ask fell: -(new ask size 7) = -7
  CHECK_NEAR(s.features(3 * ms).ofi_w, 3.0 - 9.0 - 7.0, 1e-12);
}

static void test_short_window_features_at_130ms() {
  SignalEngine s(model());
  feed_scenario(s);
  const SignalFeatures f = s.features(130 * ms);
  CHECK_NEAR(f.ofi, 20.0, 1e-12);              // window (30,130]: updates at 50 (+5) and 120 (+15); the one at 0 is out
  CHECK_NEAR(f.trade_flow, 1.0, 1e-12);        // +3 at 60 and -2 at 130
  CHECK_NEAR(f.past_ret, 1.0, 1e-12);          // mid 101.5 now, mid in force at 30 ms was 100.5
  CHECK_NEAR(f.imbalance, -1.0 / 11.0, 1e-12); // (5 - 6) / 11
}

static void test_long_window_has_no_history_yet_at_130ms() {
  SignalEngine s(model());
  feed_scenario(s);
  const SignalFeatures f = s.features(130 * ms);
  CHECK_NEAR(f.ofi_w, 20.0, 1e-12);
  CHECK_NEAR(f.trade_flow_w, 1.0, 1e-12);
  CHECK_NEAR(f.past_ret_w, 0.0, 1e-12);        // no quote existed 1 s ago: treated as no move
  CHECK(!s.ready(130 * ms));
}

static void test_windows_roll_forward_and_boundaries_are_half_open() {
  SignalEngine s(model());
  feed_scenario(s);
  (void)s.features(130 * ms);
  s.on_trade(900 * ms, Side::Buy, 4);
  const SignalFeatures f = s.features(1000 * ms);
  CHECK(s.ready(1000 * ms));                   // first quote at 0 + 1 s <= 1000 ms
  CHECK_NEAR(f.ofi, 0.0, 1e-12);               // nothing in (900, 1000]
  CHECK_NEAR(f.trade_flow, 0.0, 1e-12);        // the trade at 900 is exactly 100 ms old: just outside (t - w, t]
  CHECK_NEAR(f.ofi_w, 20.0, 1e-12);            // (0, 1000]: the update at 0 (value 0) is exactly 1 s old: out; 50 and 120 stay
  CHECK_NEAR(f.trade_flow_w, 3.0 - 2.0 + 4.0, 1e-12);
  CHECK_NEAR(f.past_ret, 0.0, 1e-12);          // mid unchanged over the last 100 ms
  CHECK_NEAR(f.past_ret_w, 1.0, 1e-12);        // mid at exactly 0 ms was 100.5 (an entry AT t - w counts), now 101.5
}

static void test_prediction_is_the_linear_formula() {
  SignalEngine s(model());
  feed_scenario(s);
  (void)s.features(130 * ms);
  s.on_trade(900 * ms, Side::Buy, 4);
  // 0.5 + 2*(-1/11) + 0.01*0 + 0.1*0 - 0.5*0 + 0.001*20 + 0.02*5 + 0.3*1
  const double expect = 0.5 - 2.0 / 11.0 + 0.02 + 0.1 + 0.3;
  CHECK_NEAR(s.predict(1000 * ms), expect, 1e-12);
}

static void test_zero_model_predicts_the_intercept() {
  SignalModel m;
  m.intercept = 0.25;
  SignalEngine s(m);
  s.on_quote(0, q(100, 10, 101, 10));
  CHECK_NEAR(s.predict(5 * ms), 0.25, 1e-12);
}

static void test_features_before_any_quote_are_zero() {
  SignalEngine s(model());
  const SignalFeatures f = s.features(10 * ms);
  CHECK(f.ofi == 0.0 && f.imbalance == 0.0 && f.past_ret == 0.0);
  CHECK(!s.ready(10'000 * ms));
}

// ---- reading signal.json -----------------------------------------------------

static const char* kSample = R"({
  "description": "text with a \"quoted\" word and a number 3",
  "horizon_s": 1.0,
  "grid_ms": 100,
  "intercept": 0.007,
  "coefficients": {
    "ofi": 0.0001,
    "imbalance": 3.5,
    "past_ret": -0.32,
    "ofi_w": 1.5e-05
  },
  "long_window_s": 1.0,
  "feature_definitions": { "imbalance": "x", "trade_flow": "never a coefficient here" }
})";

static void test_parse_sample() {
  SignalModel m;
  std::string err;
  CHECK(parse_signal(kSample, m, &err));
  CHECK_NEAR(m.intercept, 0.007, 1e-15);
  CHECK_NEAR(m.horizon_s, 1.0, 1e-15);
  CHECK(m.short_window_ns == 100 * ms && m.long_window_ns == 1000 * ms);
  CHECK_NEAR(m.c_ofi, 0.0001, 1e-15);
  CHECK_NEAR(m.c_imbalance, 3.5, 1e-15);
  CHECK_NEAR(m.c_past_ret, -0.32, 1e-15);
  CHECK_NEAR(m.c_ofi_w, 1.5e-05, 1e-18);
  CHECK_NEAR(m.c_trade_flow, 0.0, 1e-15);     // absent from "coefficients": weight 0 (the name elsewhere must not leak in)
  CHECK_NEAR(m.c_trade_flow_w, 0.0, 1e-15);
}

static void test_parse_rejects_missing_fields() {
  SignalModel m;
  std::string err;
  CHECK(!parse_signal(R"({"horizon_s": 1, "grid_ms": 100, "long_window_s": 1, "coefficients": {}})", m, &err));
  CHECK(err.find("intercept") != std::string::npos);
  CHECK(!parse_signal(R"({"intercept": 0, "grid_ms": 100, "long_window_s": 1, "coefficients": {}})", m, &err));
  CHECK(!parse_signal(R"({"intercept": 0, "horizon_s": 1, "grid_ms": 100, "long_window_s": 1})", m, &err));
  CHECK(!parse_signal(R"({"intercept": 0, "horizon_s": 1, "grid_ms": 100, "long_window_s": 0.01, "coefficients": {}})", m, &err));
  CHECK(!load_signal("/nonexistent/signal.json", m, &err));
}

// The real file produced by the research code (concept 03) must parse and carry its known values.
static void test_real_signal_file_from_the_research_code() {
  const std::string path = std::string(LOBSTAR_ROOT) + "/concepts/03-signal-research/findings/signal.json";
  SignalModel m;
  std::string err;
  if (!load_signal(path, m, &err)) {
    std::printf("  FAIL cannot load %s: %s\n", path.c_str(), err.c_str());
    ++g_failures;
    return;
  }
  CHECK_NEAR(m.horizon_s, 1.0, 1e-12);
  CHECK(m.short_window_ns == 100 * ms && m.long_window_ns == 1000 * ms);
  CHECK(m.c_imbalance > 3.0 && m.c_imbalance < 4.5);   // the dominant term in the study
  CHECK(m.c_past_ret < 0.0);
}

int main() {
  RUN(test_ofi_formula_cases);
  RUN(test_short_window_features_at_130ms);
  RUN(test_long_window_has_no_history_yet_at_130ms);
  RUN(test_windows_roll_forward_and_boundaries_are_half_open);
  RUN(test_prediction_is_the_linear_formula);
  RUN(test_zero_model_predicts_the_intercept);
  RUN(test_features_before_any_quote_are_zero);
  RUN(test_parse_sample);
  RUN(test_parse_rejects_missing_fields);
  RUN(test_real_signal_file_from_the_research_code);
  return finish();
}
