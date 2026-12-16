#include "media/media_headers.hpp"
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
static void w32(std::vector<uint8_t>& v, size_t o, uint32_t x) { for (int i = 0; i < 4; i++) v[o + i] = x >> (8 * i); }
static Mem ipu() { Mem m; m.d.assign(100, 0); std::memcpy(m.d.data(), "ipum", 4); w32(m.d, 4, 92); m.d[8] = 0x80; m.d[9] = 2; m.d[10] = 0x50; m.d[11] = 1; w32(m.d, 12, 3); return m; }
static Mem idx(uint32_t o2 = 50) { Mem m; m.d.assign(20 + 12, 0); std::memcpy(m.d.data(), "IPUX", 4); w32(m.d, 4, 20); w32(m.d, 8, 12); w32(m.d, 12, 1); w32(m.d, 16, 3); w32(m.d, 20, 16); w32(m.d, 24, 30); w32(m.d, 28, o2); return m; }
static Mem mih() { Mem m; m.d.assign(64, 0); w32(m.d, 0, 64); w32(m.d, 8, 4); w32(m.d, 12, 48000); w32(m.d, 16, 47104); w32(m.d, 20, 129); return m; }
int main() {
  auto h = parseIpuHeader(ipu()); assert(h && h->width == 640 && h->height == 336 && h->frames == 3);
  { Mem b = ipu(); w32(b.d, 4, 91); assert(parseIpuHeader(b).error() == Err::Format); }
  { Mem b = ipu(); b.d[0] = 'x'; assert(parseIpuHeader(b).error() == Err::Unsupported); }
  { Mem b = ipu(); b.d.resize(10); assert(!parseIpuHeader(b)); }
  auto x = parseIpuIndex(idx()); assert(x && x->offsets.size() == 3 && x->offsets[2] == 50);
  assert(!parseIpuIndex(idx(30)));                       // not strictly increasing
  { Mem b = idx(); w32(b.d, 16, 0x7FFFFFFF); assert(!parseIpuIndex(b)); }
  auto m = parseMih(mih()); assert(m && m->channels == 4 && m->blocksPerChannel == 129);
  { Mem b = mih(); w32(b.d, 16, 47105); assert(!parseMih(b)); }
  std::mt19937 rng(5);
  for (int i = 0; i < 20000; i++) {
    Mem a = ipu(), b = idx(), c = mih(); a.d[rng() % a.d.size()] = rng(); b.d[rng() % b.d.size()] = rng(); c.d[rng() % c.d.size()] = rng();
    (void)parseIpuHeader(a); (void)parseIpuIndex(b); (void)parseMih(c);
  }
}
