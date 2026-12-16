// Synthetic .pkf index (grammar inferred from observation); no real media.
#include "media/pkf.hpp"
#include <cassert>
#include <cstring>
using namespace kc;
struct Mem : IReadOnlySource {
  std::vector<uint8_t> d;
  uint64_t size() const override { return d.size(); }
  std::string identity() const override { return "mem"; }
  std::expected<size_t, Err> readAt(uint64_t o, void* p, size_t l) const override {
    if (o > d.size() || l > d.size() - o) return std::unexpected(Err::OutOfRange);
    std::memcpy(p, d.data() + o, l); return l;
  }
};
static void be(std::vector<uint8_t>& v, uint32_t x) { for (int i = 3; i >= 0; i--) v.push_back(uint8_t(x >> (8 * i))); }
// names + sizes -> file with contiguous payloads; `skew` shifts the first offset, `badName` replaces the second name.
static Mem build(std::vector<std::pair<std::string, uint32_t>> f, int skew = 0, int tail = 0) {
  size_t idx = 18; for (auto& [n, s] : f) idx += 4 + n.size() + 1 + 8;   // header, then tag + name + NUL + offset + size per entry
  Mem m; std::memcpy((m.d.resize(18), m.d.data()), "PACKAGE \x01\0\0\0\0\x07\0\0\xEE\xE1", 18);
  uint32_t off = uint32_t(idx) + skew; size_t k = 0;
  for (auto& [n, s] : f) { be(m.d, 0xA0A0A000u + uint32_t(k++)); m.d.insert(m.d.end(), n.begin(), n.end()); m.d.push_back(0); be(m.d, off); be(m.d, s); off += s; }
  uint32_t total = 0; for (auto& [n, s] : f) total += s;
  m.d.resize(m.d.size() + total + tail, 0x5A);
  return m;
}
int main() {
  Mem m = build({{"game\\data\\a.xml", 100}, {"game\\data\\b.mp4", 5000}, {"game\\c.jpg", 7}});
  auto r = parsePkf(m); assert(r && r->entries.size() == 3);
  assert(r->entries[0].name == "game\\data\\a.xml" && r->entries[1].size == 5000 && r->entries[2].offset == r->entries[1].offset + 5000);
  assert(r->entries[0].offset == r->dataStart && r->entries[0].tag == 0xA0A0A000u);
  assert(!parsePkf(build({{"a\\b", 10}}, 0, 5)));                        // data past the last entry
  assert(!parsePkf(build({{"a\\b", 10}}, 3)));                           // first offset not at the end of the index
  assert(!parsePkf(build({{"a\\..\\b", 10}})) && !parsePkf(build({{"\\abs", 10}})) && !parsePkf(build({{"c:\\x", 10}})) && !parsePkf(build({{"a\\\\b", 10}})));
  assert(!parsePkf(build({{"a\x01z", 10}})));                            // control byte in a name
  Mem bad = m; bad.d[0] = 'X'; assert(!parsePkf(bad));
  { Mem t = build({{"x", 10}}); size_t p = 18 + 4 + 2 + 4; t.d[p] = 0xFF; assert(!parsePkf(t)); }   // size field beyond the file
  for (size_t n : {size_t(0), size_t(10), size_t(20), size_t(40)}) { Mem t = m; t.d.resize(n); assert(!parsePkf(t)); }   // truncated
  Mem noz = m; for (size_t i = 22; i < 40; i++) if (noz.d[i] == 0) noz.d[i] = 'q'; assert(!parsePkf(noz));            // unterminated names
}
