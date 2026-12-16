#include "media/pak.hpp"
#include <algorithm>
#include <cstring>
namespace kc {
namespace {
constexpr size_t kWindow = 4u << 20, kMaxCount = 100000, kExtTable = 0x114, kTable = 0x198;
constexpr uint64_t kSector = 2048;
uint32_t le32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>(p[3]) << 24; }
bool nameOk(const std::string& n) {
  if (n.empty()) return false;
  for (unsigned char c : n) if (c < 0x20 || c == 0x7F || c == '/') return false;
  size_t i = 0;  // reject "." and ".." components
  while (i <= n.size()) {
    size_t j = n.find('\\', i); if (j == std::string::npos) j = n.size();
    std::string c = n.substr(i, j - i);
    if (c == "." || c == "..") return false;
    i = j + 1;
  }
  return true;
}
}
std::expected<PakIndex, Err> parsePak(const IReadOnlySource& src) {
  std::vector<uint8_t> d(std::min<uint64_t>(src.size(), kWindow));
  if (d.size() < kTable) return std::unexpected(Err::Format);
  auto r = src.readAt(0, d.data(), d.size());
  if (!r) return std::unexpected(r.error());
  if (*r != d.size()) return std::unexpected(Err::Io);
  PakIndex ix;
  if (!std::memcmp(d.data(), "SceeWhPk", 8)) ix.hasHash = false;
  else if (!std::memcmp(d.data(), "SceeWhPC", 8)) ix.hasHash = true;  // hash field present: observed, not derived
  else return std::unexpected(Err::Unsupported);
  ix.magic.assign(reinterpret_cast<char*>(d.data()), 8);
  if (d[8] != '[' || d[0x1A] != ']') return std::unexpected(Err::Format);
  ix.stamp.assign(reinterpret_cast<char*>(&d[8]), 19);
  ix.field1c = le32(&d[0x1C]);
  uint32_t count = le32(&d[0x20]);
  if (count == 0 || count > kMaxCount) return std::unexpected(Err::Format);
  size_t p = kExtTable;  // NUL-terminated names, area is zero-filled up to the table
  while (p < kTable && d[p]) {
    size_t e = p;
    while (e < kTable && d[e]) e++;
    if (e >= kTable || ix.exts.size() >= 32) return std::unexpected(Err::Format);
    ix.exts.emplace_back(reinterpret_cast<char*>(&d[p]), e - p);
    p = e + 1;
  }
  if (ix.exts.empty()) return std::unexpected(Err::Format);
  for (size_t i = p; i < kTable; i++) if (d[i]) return std::unexpected(Err::Format);
  const size_t fixed = 11 + (ix.hasHash ? 4 : 0);  // start u24, attr u32, size u32, [hash u32]
  const uint64_t total = src.size();
  std::string prev;
  uint64_t lastOff = 0;
  p = kTable;
  while (ix.entries.size() < count) {
    if (p + fixed + 2 > d.size()) return std::unexpected(Err::Format);
    const uint8_t* q = &d[p];
    uint64_t off = static_cast<uint64_t>(q[0] | q[1] << 8 | q[2] << 16) * kSector;
    uint8_t keep = q[3], nlen = q[4];  // shared prefix length, token length + 1
    uint32_t size = le32(q + 7), hash = ix.hasHash ? le32(q + 11) : 0;
    uint16_t attr = static_cast<uint16_t>(q[5] | q[6] << 8);
    p += fixed;
    if (nlen < 1 || p + nlen > d.size() || keep > prev.size()) return std::unexpected(Err::Format);
    std::string name = prev.substr(0, keep) + std::string(reinterpret_cast<char*>(&d[p]), nlen - 1);
    p += nlen - 1;
    uint8_t type = d[p++];
    if (type < 1 || type > ix.exts.size() || !nameOk(name)) return std::unexpected(Err::Format);
    if (off < lastOff || off > total || size > total - off) return std::unexpected(Err::Format);
    lastOff = off;
    prev = name;
    ix.entries.push_back({std::move(name), ix.exts[type - 1], off, size, hash, attr});
  }
  return ix;
}
}
