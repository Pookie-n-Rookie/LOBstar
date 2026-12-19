#pragma once
// The signal from concept 03, evaluated on a live stream.
//
// signal.json (written by the research code) holds a linear formula:
//     predicted mid change over the next horizon, in ticks = intercept + sum(coefficient * feature)
// This file computes the same features the research code does, with the same definitions:
//
//   imbalance      (bid_qty - ask_qty) / (bid_qty + ask_qty) now
//   ofi, ofi_w     order flow imbalance of the quote updates inside (t - w, t]   (w = grid step, long window)
//   trade_flow(_w) signed aggressor volume of the trades inside (t - w, t]
//   past_ret(_w)   mid(t) - mid(t - w), where mid(t - w) is the mid in force at that time
//
// No Python runs here. The only link with the research code is that one JSON file, plus a test
// that checks the two implementations give the same numbers on real data.

#include <cstdint>
#include <deque>
#include <string>

#include "lobstar/exchange_sim.hpp"

namespace lobstar::mm {

struct SignalModel {
  double intercept = 0.0;
  double horizon_s = 1.0;
  Ns short_window_ns = 100'000'000;
  Ns long_window_ns = 1'000'000'000;
  double c_ofi = 0, c_imbalance = 0, c_trade_flow = 0, c_past_ret = 0;
  double c_ofi_w = 0, c_trade_flow_w = 0, c_past_ret_w = 0;
};

// Parse the text of signal.json. Returns false and fills *err when a required field is missing.
bool parse_signal(const std::string& json_text, SignalModel& out, std::string* err);
bool load_signal(const std::string& path, SignalModel& out, std::string* err);

struct SignalFeatures {
  double ofi = 0, imbalance = 0, trade_flow = 0, past_ret = 0;
  double ofi_w = 0, trade_flow_w = 0, past_ret_w = 0;
};

class SignalEngine {
 public:
  explicit SignalEngine(const SignalModel& m) : m_(m) {}

  // One COMPLETE quote update at time ts.
  void on_quote(Ns ts, const TopQuote& q);
  // A trade at time ts. aggressor is the side that crossed the spread.
  void on_trade(Ns ts, Side aggressor, Qty qty);

  // True once a full long window of history exists (otherwise the features are not comparable).
  bool ready(Ns ts) const { return have_first_ && first_ts_ + m_.long_window_ns <= ts; }

  // Features and prediction at time ts (ts must not be earlier than the last update).
  SignalFeatures features(Ns ts);
  double predict(Ns ts) {
    const SignalFeatures f = features(ts);
    return m_.intercept + m_.c_ofi * f.ofi + m_.c_imbalance * f.imbalance + m_.c_trade_flow * f.trade_flow +
           m_.c_past_ret * f.past_ret + m_.c_ofi_w * f.ofi_w + m_.c_trade_flow_w * f.trade_flow_w +
           m_.c_past_ret_w * f.past_ret_w;
  }
  const SignalModel& model() const { return m_; }

 private:
  struct Item {
    Ns ts;
    double v;
  };
  // Sum of values whose time is inside (t - w, t].
  struct Window {
    Ns w = 0;
    std::deque<Item> items;
    double sum = 0.0;
    void push(Ns ts, double v) {
      items.push_back({ts, v});
      sum += v;
    }
    double at(Ns t) {
      while (!items.empty() && items.front().ts + w <= t) {
        sum -= items.front().v;
        items.pop_front();
      }
      return sum;
    }
  };
  // The mid that was in force at time t - w.
  struct Lag {
    Ns w = 0;
    std::deque<Item> mids;
    double at(Ns t, double current_mid) {
      while (mids.size() >= 2 && mids[1].ts + w <= t) mids.pop_front();
      if (mids.empty() || mids.front().ts + w > t) return current_mid;  // not enough history: no move
      return mids.front().v;
    }
  };

  SignalModel m_;
  bool have_first_ = false, have_prev_ = false;
  Ns first_ts_ = 0;
  TopQuote prev_, cur_;
  double cur_mid_ = 0.0;
  Window ofi_s_, ofi_l_, flow_s_, flow_l_;
  Lag lag_s_, lag_l_;
  bool windows_set_ = false;
  void set_windows();
};

}  // namespace lobstar::mm
