// feature_dump: replay an event file and write the engine's features at marked update boundaries.
//
//   feature_dump <file.lobev> <out.bin>
//
// An event whose `id` is non-zero marks the end of one source update (see
// scripts/convert_bookticker.py: id = row number + 1). After such an event the tool writes one
// 56-byte little-endian record:
//
//   u64 row | i32 bid | i32 ask | u64 bid_qty | u64 ask_qty | f64 mid | f64 imbalance | f64 microprice
//
// The research code reads this file and checks its own features against these values, so the
// two implementations cannot silently drift apart. Prices are ticks and quantities lots.

#include <cstdint>
#include <cstdio>
#include <string>

#include "lobstar/event_file.hpp"
#include "lobstar/replay.hpp"

using namespace lobstar;

namespace {

#pragma pack(push, 1)
struct Record {
  std::uint64_t row;
  std::int32_t bid;
  std::int32_t ask;
  std::uint64_t bid_qty;
  std::uint64_t ask_qty;
  double mid;
  double imbalance;
  double microprice;
};
#pragma pack(pop)
static_assert(sizeof(Record) == 56);

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) {
    std::fprintf(stderr, "usage: %s <file.lobev> <out.bin>\n", argv[0]);
    return 2;
  }
  std::string err;
  const auto file = EventFile::open(argv[1], &err);
  if (!file) {
    std::fprintf(stderr, "error: %s\n", err.c_str());
    return 1;
  }
  std::FILE* out = std::fopen(argv[2], "wb");
  if (!out) {
    std::perror("open output");
    return 1;
  }
  const FileHeader& h = file->header();
  OrderBook book(book_config_of(h));
  std::uint64_t written = 0;

  auto hook = [&](const Event& ev, const TopOfBook& top, const Features& f, const OrderBook&) {
    if (ev.id == 0 || !top.has_bid || !top.has_ask) return;
    const Record r{ev.id - 1, top.bid, top.ask, top.bid_qty, top.ask_qty, f.mid, f.imbalance, f.microprice};
    std::fwrite(&r, sizeof r, 1, out);
    ++written;
  };
  const ReplayStats st = replay<false>(file->events(), book, h.min_price, ReplayOptions{}, hook);
  std::fclose(out);
  std::printf("events %llu, records %llu, rejected %llu, fills %llu\n", static_cast<unsigned long long>(st.events),
              static_cast<unsigned long long>(written), static_cast<unsigned long long>(st.rejected),
              static_cast<unsigned long long>(st.trades));
  return 0;
}
