#include "media/fnt.hpp"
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
static std::vector<uint8_t> make(uint32_t n, size_t tail) {
  std::vector<uint8_t> v(64 + 5 * n + tail, 0); put32(v, 0, n); put32(v, 28, 64); put32(v, 32, 64 + 2 * n); put32(v, 36, 64 + 4 * n); put32(v, 40, 64 + 5 * n);
  for (uint32_t i = 0; i < n; i++) { v[64 + 2 * i] = 0x01; v[64 + 2 * i + 1] = uint8_t(0x41 + i); v[64 + 2 * n + 2 * i] = uint8_t(i * 3); v[64 + 2 * n + 2 * i + 1] = 1; v[64 + 4 * n + i] = uint8_t(10 + i); }
  return v;
}
int main() {
  Mem ok(make(5, 7)); auto m = parseFnt(ok); assert(m && m->glyphs.size() == 5 && m->tailSize == 7);
  assert(m->glyphs[2].code == 0x0143 && m->glyphs[2].x == (6 | 1 << 8) && m->glyphs[2].width == 12 && m->has(0x0143) && !m->has(0x41));   // BE code, LE x
  { auto v = make(5, 0); put32(v, 36, 64 + 4 * 5 + 1); assert(!parseFnt(Mem(v))); }                                    // width table offset gap
  { auto v = make(5, 0); put32(v, 40, 100000); assert(!parseFnt(Mem(v))); }                                              // tail beyond file
  { auto v = make(5, 0); put32(v, 0, 0); assert(!parseFnt(Mem(v))); put32(v, 0, 1000000); assert(!parseFnt(Mem(v))); }
  assert(!parseFnt(Mem(std::vector<uint8_t>(10))));
  std::mt19937 g(4); auto base = make(9, 20);
  for (int i = 0; i < 20000; i++) { auto v = base; for (int k = 0; k < 4; k++) v[g() % v.size()] = uint8_t(g()); (void)parseFnt(Mem(v)); }
}
