#pragma once
#include "core/read_only_source.hpp"
#include <array>
#include <vector>
namespace kc {
// SingStar ".tx2" texture: palettised, 4 bits (16 colours) or 8 bits (256 colours) per pixel.
//   header: 22 u32 LE words; "TX2\0", word3 = width | height << 16 (bit 15 of the width is set on some files, meaning unknown),
//   word16 = pixel byte count. Pixels at 0x100, RGBA palette (alpha 0..0x80, 0x80 = opaque) at 0x100 + pixelBytes + 0x100.
//   Width/height are padded up to powers of two in storage; pixelBytes = pw*ph/2 (4 bpp) or pw*ph (8 bpp).
// Stored pixel order is a GF(2)-linear permutation of the (x,y) bits (GS-style block swizzle). 8 bpp palettes use the GS CSM1
// entry swizzle (entries 8..15 swap with 16..23). Known layouts: 4 bpp = the 5 font atlas sizes; 8 bpp = pw >= 64 and ph >= 64.
// Anything else (non-power-of-two storage, 16/32 bpp, 32-wide or 32-high 8 bpp) gives Err::Unsupported.
struct Tx2Image {
  uint32_t width = 0, height = 0;             // visible size (the storage may be padded)
  int bpp = 0;                                // 4 or 8
  std::vector<uint8_t> index;                 // width*height palette indices, row-major
  std::array<uint32_t, 256> palette{};        // RGBA bytes as r | g<<8 | b<<16 | a<<24 (4 bpp: entries 0..15 used)
  std::vector<uint8_t> rgba() const;          // width*height*4 bytes, alpha scaled so 0x80 -> 255
};
std::expected<Tx2Image, Err> parseTx2(const IReadOnlySource& s);
}
