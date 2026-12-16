#include "media/pkf.hpp"
#include <cstring>
namespace kc {
namespace {
uint32_t be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
constexpr size_t kHeader = 18, kMaxIndex = 4u << 20, kMaxName = 512, kMaxEntries = 1u << 20;
bool goodName(const std::string& n) {
  if (n.empty() || n.size() > kMaxName || n[0] == '\\' || n[0] == '/' || n.find(':') != std::string::npos) return false;
  for (unsigned char c : n) if (c < 0x20 || c >= 0x7F) return false;
  size_t i = 0; while (i <= n.size()) { size_t j = n.find('\\', i); if (j == std::string::npos) j = n.size(); if (n.compare(i, j - i, "..") == 0 || n.compare(i, j - i, ".") == 0 || j == i) return false; i = j + 1; }
  return true;
}
}
std::expected<PkfIndex, Err> parsePkf(const IReadOnlySource& src) {
  const uint64_t total = src.size();
  if (total < kHeader + 14) return std::unexpected(Err::Format);
  const size_t n = size_t(std::min<uint64_t>(total, kMaxIndex));
  std::vector<uint8_t> b(n);
  auto r = src.readAt(0, b.data(), n); if (!r) return std::unexpected(r.error());
  if (*r != n) return std::unexpected(Err::Io);
  if (std::memcmp(b.data(), "PACKAGE ", 8) != 0) return std::unexpected(Err::Format);
  PkfIndex ix; size_t pos = kHeader; uint64_t expect = 0;
  while (true) {
    if (ix.entries.size() >= kMaxEntries || pos + 4 >= n) return std::unexpected(Err::Format);
    const uint32_t tag = be32(&b[pos]);
    const uint8_t* z = static_cast<const uint8_t*>(std::memchr(&b[pos + 4], 0, n - pos - 4)); if (!z) return std::unexpected(Err::Format);
    const size_t nameEnd = size_t(z - b.data());
    if (nameEnd + 9 > n) return std::unexpected(Err::Format);
    PkfEntry e; e.name.assign(reinterpret_cast<const char*>(&b[pos + 4]), nameEnd - pos - 4); e.tag = tag;
    e.offset = be32(&b[nameEnd + 1]); e.size = be32(&b[nameEnd + 5]);
    if (!goodName(e.name)) return std::unexpected(Err::Format);
    if (e.offset > total || e.size > total - e.offset) return std::unexpected(Err::OutOfRange);   // also covers offset+size overflow
    if (ix.entries.empty()) { ix.dataStart = e.offset; expect = e.offset; }
    if (e.offset != expect) return std::unexpected(Err::Format);   // contiguous, in order
    expect = e.offset + e.size;
    ix.entries.push_back(std::move(e)); pos = nameEnd + 9;
    if (pos == ix.dataStart) break;
    if (pos > ix.dataStart) return std::unexpected(Err::Format);   // index runs into the data
  }
  if (expect != total) return std::unexpected(Err::Format);
  return ix;
}
}
