#include "media/tga.hpp"
namespace kc {
std::expected<TgaImage, Err> parseTga(const IReadOnlySource& s) {
  constexpr uint64_t kMax = 16u << 20; constexpr size_t kHdr = 18;
  const uint64_t sz = s.size();
  if (sz < kHdr || sz > kMax) return std::unexpected(Err::Format);
  std::vector<uint8_t> b(sz);
  auto r = s.readAt(0, b.data(), b.size());
  if (!r) return std::unexpected(r.error());
  if (*r != sz) return std::unexpected(Err::Io);
  const uint8_t idLen = b[0], cmapType = b[1], type = b[2], bpp = b[16], desc = b[17];
  const uint32_t w = b[12] | b[13] << 8, h = b[14] | b[15] << 8;
  if (cmapType != 0 || type != 2) return std::unexpected(Err::Unsupported);
  if (bpp != 24 && bpp != 32) return std::unexpected(Err::Unsupported);
  if (!w || !h || w > 8192 || h > 8192) return std::unexpected(Err::Format);
  const uint64_t pix = uint64_t(w) * h, bytes = pix * (bpp / 8), off = kHdr + idLen;
  if (off + bytes > sz) return std::unexpected(Err::Format);
  TgaImage img; img.width = w; img.height = h; img.rgba.resize(pix * 4);
  const bool topDown = desc & 0x20; const unsigned n = bpp / 8;
  for (uint32_t y = 0; y < h; y++) {
    const uint8_t* row = &b[off + uint64_t(topDown ? y : h - 1 - y) * w * n]; uint8_t* o = &img.rgba[uint64_t(y) * w * 4];
    for (uint32_t x = 0; x < w; x++) { o[4 * x] = row[n * x + 2]; o[4 * x + 1] = row[n * x + 1]; o[4 * x + 2] = row[n * x]; o[4 * x + 3] = n == 4 ? row[n * x + 3] : 255; }   // BGR(A) -> RGBA
  }
  return img;
}
}
