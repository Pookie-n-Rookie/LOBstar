#include "lobstar/event_file.hpp"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstring>
#include <fstream>
#include <utility>

namespace lobstar {

namespace {
void set_err(std::string* err, const std::string& msg) {
  if (err != nullptr) *err = msg;
}
}  // namespace

std::optional<EventFile> EventFile::open(const std::string& path, std::string* err) {
  const int fd = ::open(path.c_str(), O_RDONLY);
  if (fd < 0) {
    set_err(err, "cannot open file: " + path);
    return std::nullopt;
  }
  struct stat st {};
  if (::fstat(fd, &st) != 0) {
    ::close(fd);
    set_err(err, "cannot stat file");
    return std::nullopt;
  }
  const auto size = static_cast<std::size_t>(st.st_size);
  if (size < sizeof(FileHeader)) {
    ::close(fd);
    set_err(err, "file smaller than the 64-byte header");
    return std::nullopt;
  }
  void* base = ::mmap(nullptr, size, PROT_READ, MAP_PRIVATE | MAP_POPULATE, fd, 0);
  ::close(fd);
  if (base == MAP_FAILED) {
    set_err(err, "mmap failed");
    return std::nullopt;
  }

  FileHeader h;
  std::memcpy(&h, base, sizeof h);
  auto fail = [&](const char* msg) {
    ::munmap(base, size);
    set_err(err, msg);
    return std::nullopt;
  };
  if (std::memcmp(h.magic, kEventMagic, sizeof kEventMagic) != 0) return fail("bad magic: not an event file");
  if (h.version != kEventFileVersion) return fail("unsupported file version");
  if (h.event_size != sizeof(Event)) return fail("unexpected record size");
  const std::size_t expected = sizeof(FileHeader) + static_cast<std::size_t>(h.event_count) * sizeof(Event);
  if (size != expected) return fail("file size does not match header (truncated or padded)");

  return std::optional<EventFile>(std::in_place, base, size);
}

EventFile& EventFile::operator=(EventFile&& o) noexcept {
  if (this != &o) {
    if (base_ != nullptr) ::munmap(base_, size_);
    base_ = std::exchange(o.base_, nullptr);
    size_ = std::exchange(o.size_, 0);
  }
  return *this;
}

EventFile::~EventFile() {
  if (base_ != nullptr) ::munmap(base_, size_);
}

bool EventFile::timestamps_sorted() const noexcept {
  const auto ev = events();
  for (std::size_t i = 1; i < ev.size(); ++i) {
    if (ev[i].ts_ns < ev[i - 1].ts_ns) return false;
  }
  return true;
}

bool write_event_file(const std::string& path, FileHeader header, const std::vector<Event>& events,
                      std::string* err) {
  std::memcpy(header.magic, kEventMagic, sizeof header.magic);
  header.version = kEventFileVersion;
  header.event_size = sizeof(Event);
  header.event_count = events.size();
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) {
    set_err(err, "cannot create file: " + path);
    return false;
  }
  out.write(reinterpret_cast<const char*>(&header), sizeof header);
  if (!events.empty()) {
    out.write(reinterpret_cast<const char*>(events.data()),
              static_cast<std::streamsize>(events.size() * sizeof(Event)));
  }
  out.flush();
  if (!out) {
    set_err(err, "write failed");
    return false;
  }
  return true;
}

}  // namespace lobstar
