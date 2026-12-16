// Synthetic UDF image built in memory; no real media.
#include "media/udf.hpp"
#include <cassert>
#include <cstring>
#include <random>
using namespace kc;
constexpr size_t BS = 2048, PS = 270;  // partition start sector
struct Mem : IReadOnlySource {
  std::vector<uint8_t> d;
  uint64_t size() const override { return d.size(); }
  std::string identity() const override { return "mem"; }
  std::expected<size_t, Err> readAt(uint64_t o, void* p, size_t l) const override {
    if (o > d.size() || l > d.size() - o) return std::unexpected(Err::OutOfRange);
    std::memcpy(p, d.data() + o, l); return l;
  }
};
static void p16(uint8_t* p, uint16_t v) { p[0] = v; p[1] = v >> 8; }
static void p32(uint8_t* p, uint32_t v) { p16(p, v); p16(p + 2, v >> 16); }
static void p64(uint8_t* p, uint64_t v) { p32(p, v); p32(p + 4, v >> 32); }
static uint8_t* sec(Mem& m, size_t s) { if (m.d.size() < (s + 1) * BS) m.d.resize((s + 1) * BS); return &m.d[s * BS]; }
static void tag(uint8_t* b, uint16_t id) {
  p16(b, id); p16(b + 2, 2); uint8_t s = 0; b[4] = 0;
  for (int i = 0; i < 16; i++) s += b[i];
  b[4] = s;
}
static uint8_t* blk(Mem& m, size_t b) { return sec(m, PS + b); }
static void fe(Mem& m, size_t b, uint8_t ftype, int adtype, std::vector<std::pair<uint32_t, uint32_t>> ads, uint64_t size, const char* inl = "") {
  uint8_t* p = blk(m, b); p[27] = ftype; p16(p + 34, adtype); p64(p + 56, size);
  size_t lad = adtype == 2 ? strlen(inl) : ads.size() * 8;
  p32(p + 172, lad);
  if (adtype == 2) memcpy(p + 176, inl, lad);
  else for (size_t i = 0; i < ads.size(); i++) { p32(p + 176 + 8 * i, ads[i].first); p32(p + 180 + 8 * i, ads[i].second); }
  tag(p, 261);
}
static size_t fid(uint8_t* p, uint8_t chars, const char* name, uint32_t lbn, bool utf16 = false) {
  size_t n = strlen(name), lfi = n ? (utf16 ? 1 + 2 * n : 1 + n) : 0;
  p[18] = chars; p[19] = lfi; p32(p + 24, lbn);
  if (n) { p[38] = utf16 ? 16 : 8; for (size_t i = 0; i < n; i++) { if (utf16) { p[39 + 2 * i] = 0; p[40 + 2 * i] = name[i]; } else p[39 + i] = name[i]; } }
  tag(p, 257); return (38 + lfi + 3) & ~size_t{3};
}
static Mem build() {
  Mem m;
  uint8_t* a = sec(m, 256); p32(a + 16, 3 * BS); p32(a + 20, 257); tag(a, 2);
  uint8_t* pd = sec(m, 257); p16(pd + 22, 0); p32(pd + 188, PS); p32(pd + 192, 100); tag(pd, 5);
  uint8_t* lv = sec(m, 258); p32(lv + 212, BS); p32(lv + 252, 0); p32(lv + 264, 6); p32(lv + 268, 1);
  lv[440] = 1; lv[441] = 6; tag(lv, 6);
  tag(sec(m, 259), 8);
  uint8_t* fs = blk(m, 0); p32(fs + 404, 1); tag(fs, 256);
  fe(m, 1, 4, 0, {{0, 0}}, 0);  // placeholder, rewritten below
  uint8_t* d = blk(m, 2); size_t o = 0;
  o += fid(d + o, 8, "", 1);
  o += fid(d + o, 2, "sub", 3);
  o += fid(d + o, 0, "big.bin", 4);
  o += fid(d + o, 0, "emb.txt", 5, true);
  fe(m, 1, 4, 0, {{static_cast<uint32_t>(o), 2}}, o);
  fe(m, 3, 4, 0, {}, 0);
  fe(m, 4, 5, 0, {{2048, 10}, {952, 20}}, 3000);
  fe(m, 5, 5, 2, {}, 5, "hello");
  for (size_t i = 0; i < 2048; i++) { blk(m, 10)[i] = i & 0xFF; blk(m, 20)[i] = (i * 7) & 0xFF; }
  sec(m, PS + 30);
  return m;
}
int main() {
  Mem m = build();
  auto v = UdfVolume::open(m); assert(v);
  auto l = (*v)->list(""); assert(l && l->size() == 3);
  assert((*l)[0].name == "sub" && (*l)[0].isDir);
  assert((*l)[1].name == "big.bin" && (*l)[1].size == 3000 && !(*l)[1].isDir);
  assert((*l)[2].name == "emb.txt" && (*l)[2].size == 5);
  auto sub = (*v)->list("/sub/"); assert(sub && sub->empty());
  auto f = (*v)->openFile("big.bin"); assert(f && (*f)->size() == 3000);
  uint8_t buf[3000];
  auto r = (*f)->readAt(0, buf, 3000); assert(r && *r == 3000);
  for (size_t i = 0; i < 2048; i++) assert(buf[i] == (i & 0xFF));
  for (size_t i = 0; i < 952; i++) assert(buf[2048 + i] == ((i * 7) & 0xFF));
  uint8_t x[16]; r = (*f)->readAt(2040, x, 16); assert(r && *r == 16 && x[0] == (2040 & 0xFF) && x[8] == 0);
  assert((*f)->readAt(2999, x, 2).error() == Err::OutOfRange);
  assert((*f)->readAt(UINT64_MAX, x, 2).error() == Err::OutOfRange);
  auto e = (*v)->openFile("emb.txt"); assert(e); char h[5]; assert((*e)->readAt(0, h, 5) && !memcmp(h, "hello", 5));
  assert(!(*v)->openFile("sub") && !(*v)->openFile("nope") && !(*v)->openFile("../x") && !(*v)->list("big.bin/x"));
  // extent pointing past end of image: error, no crash
  { Mem b = build(); p32(blk(b, 4) + 180, 0xFFFFFFF0u); tag(blk(b, 4), 261);
    auto vb = UdfVolume::open(b); assert(vb); auto fb = (*vb)->openFile("big.bin"); assert(fb);
    assert(!(*fb)->readAt(0, buf, 10)); }
  // 32-bit-length quirk: single short_ad == file size >= 1 GiB must be accepted as one extent
  { Mem b = build(); fe(b, 4, 5, 0, {{0xE4020800u, 10}}, 0xE4020800u);
    auto vb = UdfVolume::open(b); assert(vb); auto fb = (*vb)->openFile("big.bin"); assert(fb && (*fb)->size() == 0xE4020800u);
    uint8_t q[4]; assert((*fb)->readAt(2046, q, 4) && q[0] == 0xFE); }
  // bad checksum / truncation
  { Mem b = build(); b.d[256 * BS + 4] ^= 1; assert(!UdfVolume::open(b)); }
  { Mem b = build(); b.d.resize(258 * BS); assert(!UdfVolume::open(b)); }
  // hostile name
  { Mem b = build(); blk(b, 2)[38 + 40 + 1 + 0] = 0; /* touch only */ Mem c = build(); uint8_t* d = blk(c, 2); for (size_t i = 0; i < 400; i++) if (!memcmp(d + i, "sub", 3)) { d[i + 1] = '/'; break; }
    auto vc = UdfVolume::open(c); assert(vc); assert(!(*vc)->list("")); }
  // light fuzz over descriptor sectors
  std::mt19937 rng(1);
  for (int it = 0; it < 3000; it++) {
    Mem b = build(); int k = 1 + rng() % 4;
    while (k--) { size_t s = (rng() % 2) ? 256 + rng() % 4 : PS + rng() % 6; b.d[s * BS + rng() % 450] = rng(); }
    auto vb = UdfVolume::open(b); if (!vb) continue;
    (void)(*vb)->list(""); (void)(*vb)->list("sub");
    if (auto ff = (*vb)->openFile("big.bin")) (void)(*ff)->readAt(0, buf, 3000);
  }
}
