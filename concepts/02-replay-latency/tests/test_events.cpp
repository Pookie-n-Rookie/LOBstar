// Event file format: round trip, and rejection of damaged files.

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "lobstar/event_file.hpp"
#include "lobstar/event_gen.hpp"

using namespace lobstar;

static int g_failures = 0;
#define CHECK(cond)                                                 \
  do {                                                              \
    if (!(cond)) {                                                  \
      std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                 \
    }                                                               \
  } while (0)

static std::string tmp(const char* name) {
  return (std::filesystem::temp_directory_path() / (std::string("lobstar_test_") + name)).string();
}

static void test_layout() {
  CHECK(sizeof(Event) == 32);
  CHECK(sizeof(FileHeader) == 64);
  CHECK(offsetof(Event, ts_ns) == 0);
  CHECK(offsetof(Event, id) == 8);
  CHECK(offsetof(Event, price) == 16);
  CHECK(offsetof(Event, qty) == 20);
  CHECK(offsetof(Event, type) == 24);
  CHECK(offsetof(Event, side) == 25);
  CHECK(offsetof(FileHeader, event_count) == 16);
  CHECK(offsetof(FileHeader, min_price) == 24);
  CHECK(offsetof(FileHeader, tick_size) == 40);
}

static void test_round_trip() {
  const GeneratedStream s = generate_l3(5000, 7);
  const std::string path = tmp("roundtrip.lobev");
  std::string err;
  CHECK(write_event_file(path, s.header, s.events, &err));
  const auto f = EventFile::open(path, &err);
  CHECK(f.has_value());
  if (!f) {
    std::printf("  %s\n", err.c_str());
    return;
  }
  CHECK(f->header().event_count == s.events.size());
  CHECK(f->header().min_price == s.header.min_price);
  CHECK(f->header().num_levels == s.header.num_levels);
  CHECK(f->events().size() == s.events.size());
  CHECK(std::memcmp(f->events().data(), s.events.data(), s.events.size() * sizeof(Event)) == 0);
  CHECK(f->timestamps_sorted());
  std::filesystem::remove(path);
}

static void test_empty_file() {
  const std::string path = tmp("empty.lobev");
  FileHeader h{};
  h.min_price = 0;
  h.num_levels = 10;
  h.max_orders = 10;
  CHECK(write_event_file(path, h, {}));
  const auto f = EventFile::open(path);
  CHECK(f.has_value());
  if (f) CHECK(f->events().empty());
  std::filesystem::remove(path);
}

static std::vector<char> slurp(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
static void spit(const std::string& path, const std::vector<char>& bytes) {
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

static void test_rejects_damaged_files() {
  const GeneratedStream s = generate_l3(100, 3);
  const std::string good = tmp("good.lobev");
  write_event_file(good, s.header, s.events);
  const std::vector<char> bytes = slurp(good);
  std::string err;

  CHECK(!EventFile::open(tmp("does_not_exist.lobev"), &err).has_value());

  const std::string bad = tmp("bad.lobev");

  spit(bad, std::vector<char>(bytes.begin(), bytes.end() - 1));  // truncated by one byte
  CHECK(!EventFile::open(bad, &err).has_value());
  CHECK(err.find("size") != std::string::npos);

  std::vector<char> padded = bytes;
  padded.push_back(0);  // one stray byte at the end
  spit(bad, padded);
  CHECK(!EventFile::open(bad, &err).has_value());

  std::vector<char> magic = bytes;
  magic[0] = 'X';
  spit(bad, magic);
  CHECK(!EventFile::open(bad, &err).has_value());
  CHECK(err.find("magic") != std::string::npos);

  std::vector<char> ver = bytes;
  ver[8] = 99;  // version field
  spit(bad, ver);
  CHECK(!EventFile::open(bad, &err).has_value());

  spit(bad, std::vector<char>(bytes.begin(), bytes.begin() + 20));  // shorter than the header
  CHECK(!EventFile::open(bad, &err).has_value());

  std::filesystem::remove(good);
  std::filesystem::remove(bad);
}

static void test_generators_are_deterministic() {
  const GeneratedStream a = generate_l3(20000, 11);
  const GeneratedStream b = generate_l3(20000, 11);
  const GeneratedStream c = generate_l3(20000, 12);
  CHECK(a.events.size() == 20000);
  CHECK(std::memcmp(a.events.data(), b.events.data(), a.events.size() * sizeof(Event)) == 0);
  CHECK(std::memcmp(a.events.data(), c.events.data(), a.events.size() * sizeof(Event)) != 0);
  const GeneratedStream l2a = generate_l2(20000, 5);
  const GeneratedStream l2b = generate_l2(20000, 5);
  CHECK(l2a.events.size() == 20000);
  CHECK(std::memcmp(l2a.events.data(), l2b.events.data(), l2a.events.size() * sizeof(Event)) == 0);
  for (std::size_t i = 1; i < a.events.size(); ++i) {
    if (a.events[i].ts_ns < a.events[i - 1].ts_ns) {
      CHECK(false);
      break;
    }
  }
}

int main() {
  struct T {
    const char* name;
    void (*fn)();
  };
  const T tests[] = {
      {"layout", test_layout},
      {"round_trip", test_round_trip},
      {"empty_file", test_empty_file},
      {"rejects_damaged_files", test_rejects_damaged_files},
      {"generators_are_deterministic", test_generators_are_deterministic},
  };
  for (const T& t : tests) {
    const int before = g_failures;
    t.fn();
    std::printf("%-34s %s\n", t.name, g_failures == before ? "ok" : "FAILED");
  }
  std::printf("\n%s (%d failed checks)\n", g_failures == 0 ? "ALL PASSED" : "FAILURES", g_failures);
  return g_failures == 0 ? 0 : 1;
}
