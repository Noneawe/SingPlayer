#include "media/fnt.hpp"
#include <algorithm>
namespace kc {
bool FntMetrics::has(uint16_t c) const { return std::any_of(glyphs.begin(), glyphs.end(), [&](const FntGlyph& g) { return g.code == c; }); }
std::expected<FntMetrics, Err> parseFnt(const IReadOnlySource& s) {
  constexpr uint64_t kMax = 1u << 20; constexpr size_t kHdr = 44;
  const uint64_t sz = s.size();
  if (sz < kHdr || sz > kMax) return std::unexpected(Err::Format);
  std::vector<uint8_t> b(sz);
  auto r = s.readAt(0, b.data(), b.size());
  if (!r) return std::unexpected(r.error());
  if (*r != sz) return std::unexpected(Err::Io);
  auto u32 = [&](size_t o) { return uint32_t(b[o]) | uint32_t(b[o + 1]) << 8 | uint32_t(b[o + 2]) << 16 | uint32_t(b[o + 3]) << 24; };
  FntMetrics m; for (int i = 0; i < 11; i++) m.words[i] = u32(i * 4);
  const uint64_t n = m.words[0], co = m.words[7], xo = m.words[8], wo = m.words[9], to = m.words[10];
  if (n == 0 || n > 20000) return std::unexpected(Err::Format);
  if (co < kHdr || xo != co + 2 * n || wo != xo + 2 * n || to != wo + n || to > sz) return std::unexpected(Err::Format);   // tables must be exactly contiguous
  m.glyphs.resize(n);
  for (size_t i = 0; i < n; i++) {
    m.glyphs[i].code = uint16_t(b[co + 2 * i] << 8 | b[co + 2 * i + 1]);
    m.glyphs[i].x = uint16_t(b[xo + 2 * i] | b[xo + 2 * i + 1] << 8);
    m.glyphs[i].width = b[wo + i];
  }
  m.tailOffset = to; m.tailSize = sz - to;
  return m;
}
}
