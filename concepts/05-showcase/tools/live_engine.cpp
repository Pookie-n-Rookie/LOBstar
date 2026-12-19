// live_engine: run the market maker on recorded data at a chosen speed and stream what it is doing to a
// display, without slowing it down.
//
//   engine thread --(snapshot every ~33 ms, lock-free queue, dropped if full)--> side thread --(JSON lines, TCP)--> bridge
//
// The engine thread never waits for the display. The side thread formats and sends; if nobody is connected it
// just discards. Dropped snapshots are counted and shown.
//
//   live_engine <signal.json> <day.lobev> [options]
//     --speed X         replay speed relative to recorded time (default 20)
//     --start-s S       start this many seconds into the day (default 0)
//     --duration-s D    event-time length of the slice (default 1800)
//     --port P          TCP port to serve on, localhost only (default 9300)
//     --wait-client     wait for a display to connect before starting
//     --loop            restart the slice when it ends
//     --cpu N           pin the engine thread to this core
//     strategy options as in mm_backtest: --beta --tolerance --half-spread --skew --qty-lots --max-pos-lots
//                       --latency-ms --fee-bps --model

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "lobstar/backtest.hpp"
#include "lobstar/spsc_queue.hpp"
#include "lobstar/snapshot.hpp"
#include "lobstar/timing.hpp"

using namespace lobstar;
using namespace lobstar::mm;
using namespace lobstar::show;

namespace {

struct Shared {
  SpscQueue<Snapshot> q{256};
  std::atomic<std::uint64_t> dropped{0};
  std::atomic<bool> client{false};
  std::atomic<bool> stop{false};
};

struct Ctx {
  Shared* sh;
  std::chrono::steady_clock::time_point t0;
  Ns base_ts;
  std::uint64_t seq = 0;
  std::size_t fills_seen = 0;
};

void fill_common(Snapshot& s, const Ctx& c, Ns ts) {
  s.seq = c.seq;
  s.ts_ns = ts >= c.base_ts ? ts - c.base_ts : 0;
  s.wall_ns = static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - c.t0).count());
  s.dropped = c.sh->dropped.load(std::memory_order_relaxed);
}

void on_tick(void* p, const LiveTick& t) {
  Ctx& c = *static_cast<Ctx*>(p);
  Snapshot s{};
  ++c.seq;
  fill_common(s, c, t.ts);
  s.kind = 0;
  s.quote_updates = t.quote_updates;
  s.trade_events = t.trade_events;
  s.fills_total = t.fills;
  s.valid = t.top.valid;
  s.bid = t.top.bid;
  s.ask = t.top.ask;
  s.bid_qty = t.top.bid_qty;
  s.ask_qty = t.top.ask_qty;
  s.mid = t.mid_ticks;
  s.signal = t.signal_ticks;
  s.signal_ready = t.signal_ready;
  s.killed = t.killed;
  s.position_lots = t.position_lots;
  s.spread_usd = t.spread_usd;
  s.inventory_usd = t.inventory_usd;
  s.fees_usd = t.fees_usd;
  s.equity_usd = t.equity_usd;
  s.bq = {t.bid.open, t.bid.live, t.bid.price, t.bid.remaining, t.bid.queue_ahead};
  s.aq = {t.ask.open, t.ask.live, t.ask.price, t.ask.remaining, t.ask.queue_ahead};
  if (t.decision_cycles && t.decision_cycles->count() > 0 && t.cycles_per_ns > 0) {
    const double k = 1.0 / t.cycles_per_ns;
    s.lat_ns[0] = static_cast<double>(t.decision_cycles->percentile(50)) * k;
    s.lat_ns[1] = static_cast<double>(t.decision_cycles->percentile(90)) * k;
    s.lat_ns[2] = static_cast<double>(t.decision_cycles->percentile(99)) * k;
    s.lat_ns[3] = static_cast<double>(t.decision_cycles->percentile(99.9)) * k;
    s.lat_ns[4] = static_cast<double>(t.decision_cycles->max()) * k;
    s.lat_samples = t.decision_cycles->count();
  }
  // New fills since the last snapshot (at most a few per 33 ms; the total is always exact).
  const std::vector<Fill>& log = *t.fill_log;
  for (; c.fills_seen < log.size(); ++c.fills_seen) {
    if (s.n_fills < kMaxFillsPerSnap) {
      const Fill& f = log[c.fills_seen];
      s.fills[s.n_fills++] = {f.ts >= c.base_ts ? f.ts - c.base_ts : 0, f.price, f.qty,
                              f.side == Side::Buy ? 0U : 1U, 0};
    }
  }
  if (!c.sh->q.try_push(s)) c.sh->dropped.fetch_add(1, std::memory_order_relaxed);  // never wait for the display
}

void push_blocking(Shared& sh, const Snapshot& s) {
  while (!sh.q.try_push(s)) std::this_thread::sleep_for(std::chrono::milliseconds(1));
}

// ---- side thread: pops snapshots and sends them as JSON lines to whoever is connected --------------------------

bool send_all(int fd, const char* data, std::size_t n) {
  while (n > 0) {
    const ssize_t k = ::send(fd, data, n, MSG_NOSIGNAL);
    if (k <= 0) return false;
    data += k;
    n -= static_cast<std::size_t>(k);
  }
  return true;
}

void side_thread(Shared& sh, int port, std::string hello) {
  const int srv = ::socket(AF_INET, SOCK_STREAM, 0);
  int one = 1;
  ::setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(static_cast<std::uint16_t>(port));
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);  // this machine only
  if (::bind(srv, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0 || ::listen(srv, 1) != 0) {
    std::perror("live_engine: cannot listen");
    std::exit(1);
  }
  ::fcntl(srv, F_SETFL, ::fcntl(srv, F_GETFL, 0) | O_NONBLOCK);
  int cli = -1;
  Snapshot s;
  char buf[4096];
  for (;;) {
    if (cli < 0) {
      const int c = ::accept(srv, nullptr, nullptr);
      if (c >= 0) {
        cli = c;
        if (send_all(cli, hello.data(), hello.size())) sh.client.store(true);
        else { ::close(cli); cli = -1; }
      }
    }
    if (sh.q.try_pop(s)) {
      if (cli >= 0) {
        const std::size_t n = to_json(s, buf, sizeof buf);
        if (n == 0 || !send_all(cli, buf, n)) {
          ::close(cli);
          cli = -1;
          sh.client.store(false);
        }
      }
    } else {
      if (sh.stop.load()) break;
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  }
  if (cli >= 0) ::close(cli);
  ::close(srv);
}

[[noreturn]] void usage(const char* why) {
  std::fprintf(stderr, "error: %s\nusage: live_engine <signal.json> <day.lobev> [options] (see the top of tools/live_engine.cpp)\n", why);
  std::exit(2);
}

}  // namespace

int main(int argc, char** argv) {
  BacktestConfig cfg;
  cfg.strategy.beta = 1.0;
  cfg.strategy.pull_tolerance_ticks = -10.0;   // the setting chosen on the train days (see concept 04 findings)
  cfg.time_decisions = true;
  cfg.keep_fills = true;
  cfg.equity_sample_ns = 0;
  double speed = 20.0, start_s = 0.0, duration_s = 1800.0;
  int port = 9300, cpu = -1;
  bool wait_client = false, loop = false;
  std::string signal_path, day_path;
  std::string model_name = "conservative";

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
    if (a == "--speed") speed = num();
    else if (a == "--start-s") start_s = num();
    else if (a == "--duration-s") duration_s = num();
    else if (a == "--port") port = static_cast<int>(num());
    else if (a == "--cpu") cpu = static_cast<int>(num());
    else if (a == "--wait-client") wait_client = true;
    else if (a == "--loop") loop = true;
    else if (a == "--beta") cfg.strategy.beta = num();
    else if (a == "--tolerance") cfg.strategy.pull_tolerance_ticks = num();
    else if (a == "--half-spread") cfg.strategy.half_spread_ticks = num();
    else if (a == "--skew") cfg.strategy.skew_ticks = num();
    else if (a == "--qty-lots") cfg.strategy.order_qty = static_cast<Qty>(num());
    else if (a == "--max-pos-lots") {
      cfg.strategy.max_position_lots = static_cast<std::int64_t>(num());
      cfg.risk.max_position_lots = cfg.strategy.max_position_lots;
    } else if (a == "--latency-ms") cfg.sim.latency_ns = static_cast<Ns>(num() * 1e6);
    else if (a == "--fee-bps") cfg.pnl.maker_fee_bps = num();
    else if (a == "--model") {
      if (i + 1 >= argc) usage("missing value for --model");
      model_name = argv[++i];
      if (model_name == "proportional") cfg.sim.model = FillModel::Proportional;
      else if (model_name != "conservative") usage("--model must be conservative or proportional");
    } else if (!a.empty() && a[0] == '-') usage(("unknown option " + a).c_str());
    else if (positional++ == 0) signal_path = a;
    else day_path = a;
  }
  if (signal_path.empty() || day_path.empty()) usage("need a signal file and an event file");
  if (speed <= 0.0 || duration_s <= 0.0 || start_s < 0.0) usage("speed and duration must be positive");

  SignalModel signal;
  std::string err;
  if (!load_signal(signal_path, signal, &err)) usage(err.c_str());
  const auto file = EventFile::open(day_path, &err);
  if (!file) usage(err.c_str());
  const auto all = file->events();
  if (all.empty()) usage("event file is empty");
  const BookConfig book = book_config_of(file->header());

  // The slice, in event time.
  const Ns t_first = all.front().ts_ns;
  const Ns t_begin = t_first + static_cast<Ns>(start_s * 1e9);
  const Ns t_end = t_begin + static_cast<Ns>(duration_s * 1e9);
  const auto by_ts = [](const Event& e, Ns t) { return e.ts_ns < t; };
  const auto lo = std::lower_bound(all.begin(), all.end(), t_begin, by_ts);
  const auto hi = std::lower_bound(lo, all.end(), t_end, by_ts);
  if (lo == hi) usage("the slice contains no events (start-s beyond the data?)");

  std::printf("live_engine: reading the data before the slice...\n");
  std::fflush(stdout);
  // Warm start: the converter writes only CHANGED levels, so a slice that begins mid-day would start with an
  // empty book. Find the latest best bid and ask before the slice and re-create them at its start.
  std::vector<Event> slice;
  slice.reserve(static_cast<std::size_t>(hi - lo) + 2);
  {
    Event bid{}, ask{};
    bool have_b = false, have_a = false;
    for (auto it = all.begin(); it != lo; ++it) {
      if (static_cast<EventType>(it->type) != EventType::LevelSet || it->qty == 0) continue;
      if (it->side == 0) { bid = *it; have_b = true; }
      else { ask = *it; have_a = true; }
    }
    if (lo != all.begin() && have_b && have_a) {
      bid.ts_ns = ask.ts_ns = lo->ts_ns;
      bid.id = 0;
      ask.id = 1;  // marks the end of a quote update
      slice.push_back(bid);
      slice.push_back(ask);
    }
  }
  slice.insert(slice.end(), lo, hi);
  const Ns base_ts = slice.front().ts_ns;

  if (cpu >= 0 && !timing::pin_to_cpu(cpu)) std::fprintf(stderr, "warning: could not pin to cpu %d\n", cpu);

  cfg.replay.mode = ClockMode::Scaled;
  cfg.replay.speed = speed;
  cfg.tick_interval_ns = static_cast<Ns>(33e6 * speed);   // one snapshot per ~33 ms of WALL time
  Shared sh;
  Ctx ctx{&sh, std::chrono::steady_clock::now(), base_ts};
  cfg.on_tick = &on_tick;
  cfg.tick_ctx = &ctx;

  char hello[2048];
  const auto& st = cfg.strategy;
  std::snprintf(hello, sizeof hello,
                "{\"t\":\"hello\",\"file\":\"%s\",\"cpu\":\"%s\",\"tick_usd\":%g,\"lot_btc\":%g,\"speed\":%g,"
                "\"slice_s\":%g,\"start_s\":%g,\"signal_horizon_s\":%g,\"config\":{\"beta\":%g,\"tolerance\":%g,"
                "\"half_spread\":%g,\"skew\":%g,\"qty_lots\":%u,\"max_pos_lots\":%lld,\"latency_ms\":%g,"
                "\"fee_bps\":%g,\"model\":\"%s\"}}\n",
                day_path.substr(day_path.find_last_of("/\\") == std::string::npos ? 0 : day_path.find_last_of("/\\") + 1).c_str(),
                timing::cpu_model().c_str(), file->header().tick_size, file->header().qty_unit, speed, duration_s,
                start_s, signal.horizon_s, st.beta, st.pull_tolerance_ticks, st.half_spread_ticks, st.skew_ticks,
                st.order_qty, (long long)st.max_position_lots, static_cast<double>(cfg.sim.latency_ns) * 1e-6,
                cfg.pnl.maker_fee_bps, model_name.c_str());
  cfg.pnl.tick_usd = file->header().tick_size;
  cfg.pnl.lot_btc = file->header().qty_unit;

  std::thread side(side_thread, std::ref(sh), port, std::string(hello));
  std::printf("live_engine: serving on 127.0.0.1:%d, %zu events in the slice, speed x%g%s\n", port, slice.size(), speed,
              wait_client ? ", waiting for a display" : "");
  std::fflush(stdout);
  if (wait_client) {
    while (!sh.client.load()) std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }

  int round = 0;
  do {
    ++round;
    ctx.t0 = std::chrono::steady_clock::now();
    ctx.seq = 0;
    ctx.fills_seen = 0;
    Snapshot start{};
    start.kind = 2;
    push_blocking(sh, start);

    const DayResult r = run_events(slice, book, signal, cfg);

    Snapshot end{};
    end.kind = 1;
    ++ctx.seq;
    fill_common(end, ctx, base_ts + static_cast<Ns>(duration_s * 1e9));
    end.quote_updates = r.quote_updates;
    end.trade_events = r.trade_events;
    end.fills_total = r.sim.fills;
    end.position_lots = r.final_position_lots;
    end.spread_usd = r.spread_usd;
    end.inventory_usd = r.inventory_usd;
    end.fees_usd = r.fees_usd;
    end.equity_usd = r.equity_usd;
    push_blocking(sh, end);
    std::printf("run %d finished: equity $%.2f, %llu fills, %llu snapshots dropped\n", round, r.equity_usd,
                (unsigned long long)r.sim.fills, (unsigned long long)sh.dropped.load());
    std::fflush(stdout);
  } while (loop);

  while (sh.q.size_approx() > 0) std::this_thread::sleep_for(std::chrono::milliseconds(5));
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  sh.stop.store(true);
  side.join();
  return 0;
}
