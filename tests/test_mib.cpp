#include "audio/mib_stream.hpp"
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
int main() {
  MihHeader h{64, 0, 4, 48000, 32, 3, {0, 1, 2, 3}};   // 2 ADPCM blocks (56 samples) per block, 3 blocks/channel
  Mem m; m.d.assign(4 * 32 * 3, 0);
  // channel c, block k: first ADPCM block = predict 0 shift 12, all nibbles = (c+1) -> sample (c+1)<<12>>12 = c+1
  for (int k = 0; k < 3; k++) for (int c = 0; c < 4; c++) for (int j = 0; j < 2; j++) {
    uint8_t* b = &m.d[(k * 4 + c) * 32 + j * 16]; b[0] = 0x0c; std::memset(b + 2, (c + 1) * 0x11, 14);
  }
  MibStream s(m, h); std::vector<std::vector<int16_t>> out; uint32_t bad = 0;
  assert(s.samplesPerBlock() == 56 && s.blocks() == 3);
  for (int k = 0; k < 3; k++) {
    auto r = s.readBlock(out, &bad); assert(r && *r && out.size() == 4);
    for (int c = 0; c < 4; c++) { assert(out[c].size() == 56); for (auto x : out[c]) assert(x == c + 1); }
  }
  auto e = s.readBlock(out); assert(e && !*e);
  s.seekBlock(2); auto r = s.readBlock(out); assert(r && *r && out[3][0] == 4);
  { Mem t; t.d.assign(10, 0); MibStream bad2(t, h); assert(!bad2.readBlock(out)); }   // source smaller than header claims
  m.d[0] = 0x50; MibStream s2(m, h); (void)s2.readBlock(out, &bad); assert(bad == 1);   // invalid predictor counted
}
