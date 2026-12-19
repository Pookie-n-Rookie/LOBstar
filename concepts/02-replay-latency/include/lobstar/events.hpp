#pragma once
// The on-disk event format. A file is a 64-byte header followed by fixed-size 32-byte
// event records. Because every record has the same size and layout, "parsing" is a
// pointer cast: the replay engine reads straight out of a memory-mapped file.
//
// The Python converter (scripts/convert_feed.py) writes exactly this layout.
// Little-endian only (checked at compile time).

#include <bit>
#include <cstdint>
#include <type_traits>

#include "lobstar/types.hpp"

namespace lobstar {

static_assert(std::endian::native == std::endian::little, "the event file format is little-endian");

enum class EventType : std::uint8_t {
  Add = 1,       // id, side, price, qty      : new limit order
  Cancel = 2,    // id                        : remove an order
  Modify = 3,    // id, price, qty            : new price and quantity for an order
  Market = 4,    // id, side, qty             : market order (aggressor)
  LevelSet = 5,  // side, price, qty          : "this price level now holds qty" (level-2 feeds)
  Trade = 6,     // side, price, qty          : a trade that happened (information only)
};

struct Event {
  std::uint64_t ts_ns;  // time the event was received, nanoseconds
  OrderId id;
  Price price;          // ticks
  Qty qty;              // lots
  std::uint8_t type;    // EventType
  std::uint8_t side;    // 0 = buy, 1 = sell
  std::uint8_t pad[6];  // zero
};
static_assert(sizeof(Event) == 32, "Event must stay 32 bytes: it is the file record");
static_assert(std::is_trivially_copyable_v<Event>);
static_assert(std::is_standard_layout_v<Event>);

inline constexpr char kEventMagic[8] = {'L', 'O', 'B', 'E', 'V', '0', '0', '1'};
inline constexpr std::uint32_t kEventFileVersion = 1;

struct FileHeader {
  char magic[8];
  std::uint32_t version;
  std::uint32_t event_size;   // must equal sizeof(Event)
  std::uint64_t event_count;
  std::int32_t min_price;     // book window: lowest price in ticks
  std::uint32_t num_levels;   // book window: number of ticks
  std::uint32_t max_orders;   // book capacity needed to replay this file
  std::uint32_t reserved0;
  double tick_size;           // quote currency per tick (information only)
  double qty_unit;            // base currency per lot (information only)
  std::uint64_t reserved1;
};
static_assert(sizeof(FileHeader) == 64, "FileHeader must stay 64 bytes: it is the file header");
static_assert(std::is_trivially_copyable_v<FileHeader>);

inline BookConfig book_config_of(const FileHeader& h) noexcept {
  return BookConfig{h.min_price, h.num_levels, h.max_orders};
}

}  // namespace lobstar
