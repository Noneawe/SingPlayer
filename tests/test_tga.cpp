#include "media/tga.hpp"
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
// 2x2 true-colour image; pixels in file order are BGR(A)
static std::vector<uint8_t> make(int bpp, uint8_t desc, uint8_t idLen = 0) {
  std::vector<uint8_t> v(18 + idLen, 0); v[0] = idLen; v[2] = 2; v[12] = 2; v[14] = 2; v[16] = uint8_t(bpp); v[17] = desc;
  const uint8_t px[4][4] = {{1, 2, 3, 40}, {4, 5, 6, 50}, {7, 8, 9, 60}, {10, 11, 12, 70}};   // file order: rows as stored
  for (auto& p : px) for (int c = 0; c < bpp / 8; c++) v.push_back(p[c]);
  const char* f = "TRUEVISION-XFILE.";  v.insert(v.end(), 8, 0); v.insert(v.end(), f, f + 18);   // footer, ignored
  return v;
}
int main() {
  auto a = parseTga(Mem(make(32, 0))); assert(a && a->width == 2 && a->height == 2);         // bottom-left origin: stored rows are flipped
  assert(a->rgba[0] == 9 && a->rgba[1] == 8 && a->rgba[2] == 7 && a->rgba[3] == 60);           // top-left output pixel = third stored pixel, BGRA -> RGBA
  auto t = parseTga(Mem(make(32, 0x20))); assert(t && t->rgba[0] == 3 && t->rgba[3] == 40);     // top-left origin: no flip
  auto c = parseTga(Mem(make(24, 0x20, 5))); assert(c && c->rgba[0] == 3 && c->rgba[3] == 255);  // 24 bpp opaque, image id skipped
  { auto v = make(32, 0); v[2] = 10; assert(parseTga(Mem(v)).error() == Err::Unsupported); }  // RLE not supported
  { auto v = make(32, 0); v[1] = 1; assert(!parseTga(Mem(v))); }
  { auto v = make(16, 0); assert(parseTga(Mem(v)).error() == Err::Unsupported); }
  { auto v = make(32, 0); v[12] = 0; v[13] = 0; assert(!parseTga(Mem(v))); }
  { auto v = make(32, 0); v[12] = 0xff; v[13] = 0x7f; assert(!parseTga(Mem(v))); }             // pixel data past EOF / too big
  assert(!parseTga(Mem(std::vector<uint8_t>(5))));
  std::mt19937 g(7); auto base = make(32, 0);
  for (int i = 0; i < 20000; i++) { auto v = base; for (int k = 0; k < 3; k++) v[g() % 18] = uint8_t(g()); (void)parseTga(Mem(v)); }
}
