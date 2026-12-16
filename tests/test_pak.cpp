// Synthetic PAK index (grammar inferred from observation); no real media.
#include "media/pak.hpp"
#include <cassert>
#include <cstring>
#include <random>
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
static void ent(std::vector<uint8_t>& t, bool hash, uint32_t start, uint8_t keep, const char* tok, uint8_t type, uint32_t size) {
  for (int i = 0; i < 3; i++) t.push_back(start >> (8 * i));
  t.push_back(keep); t.push_back(strlen(tok) + 1); t.push_back(0); t.push_back(0);
  for (int i = 0; i < 4; i++) t.push_back(size >> (8 * i));
  if (hash) for (int i = 0; i < 4; i++) t.push_back(0xA0 + i);
  t.insert(t.end(), tok, tok + strlen(tok)); t.push_back(type);
}
static Mem build(bool hash, uint32_t count = 4, uint32_t secondStart = 10, uint8_t keep2 = 7) {
  Mem m; m.d.assign(0x198, 0);
  std::memcpy(m.d.data(), hash ? "SceeWhPC[27/03/08,10:12:58]" : "SceeWhPk[27/03/08,10:12:58]", 27);
  m.d[0x1C] = 9; m.d[0x20] = count;
  std::memcpy(&m.d[0x114], "ipu\0mib\0", 8);
  std::vector<uint8_t> t;
  ent(t, hash, 5, 0, "5\\movie", 1, 4096);
  ent(t, hash, secondStart, keep2, "usic", 2, 2049);       // "5\music"
  ent(t, hash, 20, 0, "6\\movie", 1, 2048);
  ent(t, hash, 25, 3, "hing", 2, 100);                      // "6\mhing"? keep 3 = "6\m"
  m.d.insert(m.d.end(), t.begin(), t.end());
  m.d.resize(30 * 2048, 0);
  return m;
}
int main() {
  for (bool hash : {false, true}) {
    Mem m = build(hash, 4, 10, 3);
    auto r = parsePak(m); assert(r);
    assert(r->hasHash == hash && r->exts.size() == 2 && r->entries.size() == 4);
    auto& e = r->entries;
    assert(e[0].name == "5\\movie" && e[0].ext == "ipu" && e[0].offset == 5 * 2048 && e[0].size == 4096);
    assert(e[1].name == "5\\music" && e[1].ext == "mib" && e[1].size == 2049);
    assert(e[3].name == "6\\mhing");
    assert(!hash || e[0].hash == 0xA3A2A1A0u);
    assert(parsePak(build(hash, 5, 10, 3)).error() == Err::Format);   // count beyond table
    assert(parsePak(build(hash, 4, 3, 3)).error() == Err::Format);    // non-monotonic start
    assert(parsePak(build(hash, 4, 29, 3)).error() == Err::Format);   // size runs past end
    assert(parsePak(build(hash, 4, 10, 30)).error() == Err::Format);  // prefix longer than previous name
  }
  { Mem b = build(false, 4, 10, 3); b.d[0] = 'X'; assert(parsePak(b).error() == Err::Unsupported); }
  { Mem b = build(false, 4, 10, 3); b.d[0x20] = 0; assert(!parsePak(b)); }
  { Mem b = build(false, 4, 10, 3); b.d.resize(0x30); assert(!parsePak(b)); }
  std::mt19937 rng(7);
  for (int i = 0; i < 5000; i++) {
    Mem b = build(i & 1, 4, 10, 3); int k = 1 + rng() % 4;
    while (k--) b.d[rng() % 0x1F0 + (rng() % 2 ? 0x100 : 0)] = rng();
    (void)parsePak(b);
  }
}
