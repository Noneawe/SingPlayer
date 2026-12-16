#include "media/game_font.hpp"
#include <cassert>
#include <cstring>
using namespace kc;
struct Mem : IReadOnlySource {
  std::vector<uint8_t> d; explicit Mem(std::vector<uint8_t> v) : d(std::move(v)) {}
  uint64_t size() const override { return d.size(); }
  std::expected<size_t, Err> readAt(uint64_t o, void* p, size_t n) const override { if (o > d.size()) return std::unexpected(Err::OutOfRange); n = std::min<uint64_t>(n, d.size() - o); std::memcpy(p, d.data() + o, n); return n; }
  std::string identity() const override { return "mem"; }
};
static void put32(std::vector<uint8_t>& v, size_t o, uint32_t x) { for (int i = 0; i < 4; i++) v[o + i] = uint8_t(x >> (8 * i)); }
// Glyphs: 'A'(w 10) at strip x 0, 'B'(w 6) at x 10, U+0105 (w 8) at x 128+4 (second band, 128 = atlas width)
static std::vector<uint8_t> fnt(uint32_t pitch) {
  const uint32_t n = 3; std::vector<uint8_t> v(64 + 5 * n, 0); put32(v, 0, n); put32(v, 24, pitch); put32(v, 28, 64); put32(v, 32, 64 + 2 * n); put32(v, 36, 64 + 4 * n); put32(v, 40, 64 + 5 * n);
  const uint16_t code[] = {0x41, 0x42, 0x105}, x[] = {0, 10, 128 + 4}; const uint8_t w[] = {10, 6, 8};
  for (int i = 0; i < 3; i++) { v[64 + 2 * i] = code[i] >> 8; v[64 + 2 * i + 1] = code[i] & 255; v[64 + 2 * n + 2 * i] = x[i] & 255; v[64 + 2 * n + 2 * i + 1] = x[i] >> 8; v[64 + 4 * n + i] = w[i]; }
  return v;
}
static std::vector<uint8_t> tx2() {
  const size_t pix = 128 * 64 / 2; std::vector<uint8_t> v(0x100 + pix + 0x100 + 64, 0);
  std::memcpy(v.data(), "TX2\0", 4); put32(v, 4, 3); put32(v, 12, 128 | 64u << 16); put32(v, 64, uint32_t(pix));
  for (int i = 0; i < 16; i++) put32(v, 0x200 + pix + 4 * i, 0x00ffffffu | uint32_t(i * 8) << 24);
  return v;
}
int main() {
  auto f = GameFont::load(Mem(fnt(27)), Mem(tx2())); assert(f && f->lineHeight() == 27);
  assert(f->textWidth("AB") == 16 && f->textWidth("A B") == 16 + 9 && f->textWidth("\xC4\x85") == 8);   // U+0105 as UTF-8
  auto l = f->layout("AB\xC4\x85?"); assert(l.size() == 3 && l[1].dx == 10 && l[1].sx == 10 && l[2].dx == 16 && l[2].sx == 4 && l[2].sy == 27 && l[2].w == 8);
  auto a = f->alphaPlane(); assert(a.size() == 128 * 64 && a[0] == 0);
  assert(!GameFont::load(Mem(fnt(2)), Mem(tx2())));        // pitch too small
  assert(!GameFont::load(Mem(fnt(65)), Mem(tx2())));       // pitch larger than atlas
  size_t i = 0; assert(utf8Next("\xC4", i) == 0xFFFD && i == 1); i = 0; assert(utf8Next("\xE2\x28\xA1", i) == 0xFFFD);
  auto g = GameFont::load(Mem(fnt(40)), Mem(tx2())); assert(g && g->layout("\xC4\x85").empty());      // second band does not fit in 64 rows at pitch 40
}
