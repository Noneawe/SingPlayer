// Synthetic IPU frames (flat grey, DC only) built from the documented bitstream syntax. No real media.
#include "video/ipu_decoder.hpp"
#include <cassert>
#include <cstring>
#include <random>
using namespace kc;
struct Bits {
  std::vector<uint8_t> v; int n = 0;
  void put(uint32_t val, int bits) { for (int i = bits - 1; i >= 0; i--) { if (n % 8 == 0) v.push_back(0); if ((val >> i) & 1) v.back() |= 0x80 >> (n % 8); n++; } }
};
// 16x16 macroblocks, flat DC: MB header, 4 luma blocks (dc size 0 = '100', EOB '10'), 2 chroma (dc size 0 = '00', EOB '10')
static std::vector<uint8_t> frame(int mbs, size_t pad, bool endcode = true) {
  Bits b; b.put(0, 8);
  for (int i = 0; i < mbs; i++) {
    if (i == 0) { b.put(0, 1); b.put(1, 1); b.put(1, 5); } else { b.put(1, 1); b.put(1, 1); }
    for (int k = 0; k < 4; k++) { b.put(4, 3); b.put(2, 2); }
    for (int k = 0; k < 2; k++) { b.put(0, 2); b.put(2, 2); }
  }
  auto v = b.v; v.insert(v.end(), pad, 0);
  if (endcode) { const uint8_t e[4] = {0, 0, 1, 0xb0}; v.insert(v.end(), e, e + 4); }
  return v;
}
// 32x32 = 2x2 macroblocks in stream (column-major) order; MB k adds +2 to the running luma DC with its first block.
static std::vector<uint8_t> frame2x2() {
  Bits b; b.put(0, 8);
  for (int i = 0; i < 4; i++) {
    if (i == 0) { b.put(0, 1); b.put(1, 1); b.put(1, 5); } else { b.put(1, 1); b.put(1, 1); }
    b.put(1, 2); b.put(2, 2); b.put(2, 2);                       // luma block 0: dc size 2 ('01'), diff +2 ('10'), EOB
    for (int k = 0; k < 3; k++) { b.put(4, 3); b.put(2, 2); }
    for (int k = 0; k < 2; k++) { b.put(0, 2); b.put(2, 2); }
  }
  auto v = b.v; const uint8_t e[4] = {0, 0, 1, 0xb0}; v.insert(v.end(), e, e + 4); return v;
}
struct Mem : IReadOnlySource {
  std::vector<uint8_t> d;
  uint64_t size() const override { return d.size(); }
  std::string identity() const override { return "mem"; }
  std::expected<size_t, Err> readAt(uint64_t o, void* p, size_t l) const override {
    if (o > d.size() || l > d.size() - o) return std::unexpected(Err::OutOfRange);
    std::memcpy(p, d.data() + o, l); return l;
  }
};
static void w32(std::vector<uint8_t>& v, size_t o, uint32_t x) { for (int i = 0; i < 4; i++) v[o + i] = x >> (8 * i); }
int main() {
  auto dec = IpuFrameDecoder::create(32, 16); assert(dec);
  for (size_t pad : {0, 1, 3, 7, 15}) {                     // padding before the end code is tolerated
    auto f = frame(2, pad); auto r = (*dec)->decode(f);
    assert(r && r->width == 32 && r->height == 16);
    for (int y = 0; y < 16; y++) for (int x = 0; x < 32; x++) assert(r->plane[0][y * r->stride[0] + x] == 128);
    assert(r->plane[1][0] == 128 && r->plane[2][0] == 128);
  }
  { auto d2 = IpuFrameDecoder::create(32, 32); assert(d2); auto f = frame2x2(); auto r = (*d2)->decode(f); assert(r);
    auto Y = [&](int x, int y) { return r->plane[0][y * r->stride[0] + x]; };
    assert(Y(0, 0) == 130 && Y(15, 15) == 130);   // stream MB 0 -> (row0,col0)
    assert(Y(0, 16) == 132 && Y(15, 31) == 132);  // stream MB 1 -> (row1,col0): column-major
    assert(Y(16, 0) == 134 && Y(31, 15) == 134);  // stream MB 2 -> (row0,col1)
    assert(Y(16, 16) == 136 && Y(31, 31) == 136); }
  { auto f = frame(2, 0, false); assert((*dec)->decode(f).error() == Err::Format); }   // no end code
  { std::vector<uint8_t> z(64, 0); assert(!(*dec)->decode(z)); }
  { auto f = frame(2, 0); f.resize(6); assert(!(*dec)->decode(f)); }
  assert(!IpuFrameDecoder::create(0, 16) && !IpuFrameDecoder::create(32, 100000) && !IpuFrameDecoder::create(30, 16));
  // IpuVideo over synthetic ipum + IPUX with 3 frames (different padding), random access
  auto f0 = frame(2, 0), f1 = frame(2, 5), f2 = frame(2, 12);
  Mem ipu; ipu.d.assign(16, 0); std::memcpy(ipu.d.data(), "ipum", 4); ipu.d[8] = 32; ipu.d[10] = 16; w32(ipu.d, 12, 3);
  Mem idx; idx.d.assign(20 + 12, 0); std::memcpy(idx.d.data(), "IPUX", 4); w32(idx.d, 4, 20); w32(idx.d, 8, 12); w32(idx.d, 12, 1); w32(idx.d, 16, 3);
  uint32_t off = 16; uint32_t offs[3];
  for (int i = 0; i < 3; i++) { auto& f = i == 0 ? f0 : i == 1 ? f1 : f2; offs[i] = off; ipu.d.insert(ipu.d.end(), f.begin(), f.end()); off += f.size(); w32(idx.d, 20 + 4 * i, offs[i]); }
  ipu.d.insert(ipu.d.end(), 7, 0);                          // container padding after the last end code
  w32(ipu.d, 4, ipu.d.size() - 8);
  auto v = IpuVideo::open(ipu, idx); assert(v && (*v)->frames() == 3 && (*v)->width() == 32 && (*v)->height() == 16);
  for (uint32_t i : {2u, 0u, 1u, 2u}) { auto r = (*v)->decode(i); assert(r && r->plane[0][0] == 128); }
  assert((*v)->decode(3).error() == Err::OutOfRange);
  { Mem bad = idx; w32(bad.d, 20, 5); assert(!IpuVideo::open(ipu, bad)); }   // first offset inside the header
  std::mt19937 rng(11);
  for (int i = 0; i < 20000; i++) { auto f = frame(2, i % 9); f[rng() % f.size()] = rng(); if (i & 1) f[rng() % f.size()] = rng(); (void)(*dec)->decode(f); }
}
