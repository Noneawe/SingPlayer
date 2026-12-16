#include "media/disc_probe.hpp"
#include <cassert>
#include <vector>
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
  Mem m; m.d.assign(257 * 2048, 0);
  uint8_t* pvd = &m.d[16 * 2048]; pvd[0] = 1; std::memcpy(pvd + 1, "CD001", 5); pvd[6] = 1;
  std::memset(pvd + 40, ' ', 32); std::memcpy(pvd + 40, "SYNTH", 5);
  m.d[256 * 2048] = 2;
  auto r = probeDisc(m); assert(r && r->iso9660 && r->udf && r->volumeId == "SYNTH");
  uint8_t x;
  assert(m.readAt(m.d.size() + 1, &x, 1).error() == Err::OutOfRange);
  Mem e; auto r2 = probeDisc(e); assert(r2 && !r2->iso9660 && !r2->udf);
}
