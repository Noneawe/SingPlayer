#include "media/tx2.hpp"
#include <cassert>
#include <cstring>
#include <random>
using namespace kc;
struct Mem : IReadOnlySource {
  std::vector<uint8_t> d; explicit Mem(std::vector<uint8_t> v) : d(std::move(v)) {}
  uint64_t size() const override { return d.size(); }
  std::expected<size_t, Err> readAt(uint64_t o, void* p, size_t n) const override { if (o > d.size()) return std::unexpected(Err::OutOfRange); n = std::min<uint64_t>(n, d.size() - o); std::memcpy(p, d.data() + o, n); return n; }
  std::string identity() const override { return "mem"; }
};
static void put32(std::vector<uint8_t>& v, size_t o, uint32_t x) { for (int i = 0; i < 4; i++) v[o + i] = uint8_t(x >> (8 * i)); }
// Synthetic texture: all-zero pixels except one stored nibble, palette = grey ramp.
static std::vector<uint8_t> make(uint32_t w, uint32_t h, int64_t nib, uint8_t val) {
  const size_t pix = size_t(w) * h / 2; std::vector<uint8_t> v(0x100 + pix + 0x100 + 64, 0);
  std::memcpy(v.data(), "TX2\0", 4); put32(v, 4, 3); put32(v, 12, w | h << 16); put32(v, 64, uint32_t(pix));
  if (nib >= 0) v[0x100 + nib / 2] |= (nib & 1) ? val << 4 : val;
  for (int i = 0; i < 16; i++) put32(v, 0x200 + pix + 4 * i, 0x00ffffffu | uint32_t(i * 8) << 24);
  return v;
}
static void at(const Tx2Image& im, uint32_t x, uint32_t y, uint8_t want) {
  assert(im.index[size_t(y) * im.width + x] == want); (void)im; (void)x; (void)y; (void)want;
}
int main() {
  { auto im = parseTx2(Mem(make(128, 64, 8, 7))); assert(im && im->width == 128 && im->height == 64); at(*im, 1, 0, 7);        // x0 -> stored bit 3
    size_t n = 0; for (auto v : im->index) n += v != 0; assert(n == 1); assert(im->palette[15] >> 24 == 120); }
  { auto im = parseTx2(Mem(make(128, 64, 256, 5))); assert(im); at(*im, 0, 1, 5); }       // stored 256 = y0 in this layout
  { auto im = parseTx2(Mem(make(128, 64, 32, 3))); assert(im); at(*im, 4, 0, 3); }                                              // x2 alone = stored bit 5
  { auto im = parseTx2(Mem(make(128, 64, 33, 3))); assert(im); at(*im, 0, 2, 3); }                                              // y1 = bits 0 and 5 (XOR with x2)
  // Every stored nibble maps to exactly one pixel, for each known size.
  std::mt19937 g(5);
  for (auto [w, h] : {std::pair{128u, 64u}, {256u, 128u}, {512u, 256u}, {512u, 512u}, {1024u, 512u}})
    for (int i = 0; i < 40; i++) {
      auto im = parseTx2(Mem(make(w, h, g() % (w * h), 9))); assert(im);
      size_t n = 0; for (auto v : im->index) n += v == 9; assert(n == 1);
    }
  assert(parseTx2(Mem(make(64, 64, -1, 0))).error() == Err::Unsupported);                                                           // 64x64 at 4 bpp: no layout seen
  // 8 bpp: one stored byte -> exactly one pixel, palette CLUT swizzle, 64x32 (narrow/short) unsupported
  auto make8 = [](uint32_t w, uint32_t h, int64_t n, uint8_t val) {
    const size_t pix = size_t(w) * h; std::vector<uint8_t> v(0x100 + pix + 0x100 + 1024, 0);
    std::memcpy(v.data(), "TX2\0", 4); put32(v, 4, 3); put32(v, 12, w | h << 16); put32(v, 64, uint32_t(pix));
    if (n >= 0) v[0x100 + n] = val;
    for (int i = 0; i < 256; i++) put32(v, 0x200 + pix + 4 * i, uint32_t(i) | 0x80000000u);
    return v;
  };
  for (auto [w, h] : {std::pair{64u, 64u}, {128u, 128u}, {256u, 64u}, {256u, 512u}, {512u, 128u}, {512u, 256u}})
    for (int i = 0; i < 40; i++) {
      auto im = parseTx2(Mem(make8(w, h, g() % (w * h), 9))); assert(im && im->bpp == 8);
      size_t n = 0; for (auto v : im->index) n += v == 9; assert(n == 1);
    }
  { auto im = parseTx2(Mem(make8(128, 128, 0, 0))); assert(im && im->palette[8] == (16u | 0x80000000u) && im->palette[16] == (8u | 0x80000000u) && im->palette[7] == (7u | 0x80000000u) && im->rgba()[3] == 255); }
  { auto im = parseTx2(Mem(make8(128, 128, 4, 5))); assert(im); at(*im, 1, 0, 5); }                  // x0 -> stored bit 2 at 8 bpp
  { auto v = make8(64, 64, -1, 0); v.resize(0x200 + 4096 - 0x100 + 0x100 + 400); auto im = parseTx2(Mem(v)); assert(im && im->palette[99] != 0 && im->palette[200] == 0); }   // short palette (100 entries)
  { auto v = make8(64, 64, -1, 0); v.resize(0x200 + 4096 + 32); assert(!parseTx2(Mem(v))); }                                                              // fewer than 16 palette entries
  assert(parseTx2(Mem(make8(64, 32, -1, 0))).error() == Err::Unsupported);
  assert(parseTx2(Mem(make8(32, 32, -1, 0))).error() == Err::Unsupported);
  { auto v = make(128, 64, -1, 0); v[0] = 'Y'; assert(!parseTx2(Mem(v))); }
  { auto v = make(128, 64, -1, 0); put32(v, 64, 5); assert(!parseTx2(Mem(v))); }
  { auto v = make(128, 64, -1, 0); v.resize(0x200); assert(!parseTx2(Mem(v))); }
  { auto v = make(128, 64, -1, 0); put32(v, 12, 200 | 64u << 16); assert(!parseTx2(Mem(v))); }               // 256x64 storage does not match the byte count
  { auto im = parseTx2(Mem(make(128, 64, 3, 1))); auto v = make(128, 64, 3, 1); put32(v, 12, 100 | 40u << 16); auto c = parseTx2(Mem(v)); assert(c && c->width == 100 && c->height == 40 && c->index.size() == 4000); (void)im; }   // visible size smaller than the padded storage
  assert(!parseTx2(Mem(std::vector<uint8_t>(10))));
  auto base = make(128, 64, 3, 1);
  for (int i = 0; i < 3000; i++) { auto v = base; for (int k = 0; k < 4; k++) v[g() % 0x100 ] = uint8_t(g()); (void)parseTx2(Mem(v)); }
}
