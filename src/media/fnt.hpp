#pragma once
#include "core/read_only_source.hpp"
#include <vector>
namespace kc {
// Metrics part of a SingStar ".fnt" (Pack_EE `font\*`): header of 11+ u32 LE words, then tables laid out back to back:
//   chars  u16 BIG-endian code points x count   at word[7]
//   x      u16 LE x-position in the glyph strip x count at word[8]   (strip wraps at the atlas width)
//   width  u8 x count                           at word[9]
//   tail   at word[10], to end of file (a 256x256 byte table in the big fonts, purpose unknown)
// word[0] = count. Glyph bitmaps are in the matching `.tx2` (see tx2.hpp).
struct FntGlyph { uint16_t code; uint16_t x; uint8_t width; };
struct FntMetrics { uint32_t words[11]; std::vector<FntGlyph> glyphs; uint64_t tailOffset = 0, tailSize = 0; bool has(uint16_t code) const; };
std::expected<FntMetrics, Err> parseFnt(const IReadOnlySource& s);
}
