#include "audio/spu_adpcm.hpp"
#include <cassert>
#include <cstring>
#include <random>
using namespace kc;
int main() {
  // silence block: shift 12 predict 0, data 0 -> zeros
  uint8_t z[16] = {0x0c, 0}; int16_t o[28]; SpuAdpcmState st;
  auto i = spuDecodeBlock(st, z, o); assert(i.valid && i.shift == 12 && i.predict == 0);
  for (int n = 0; n < 28; n++) assert(o[n] == 0);
  // 0xaa data, predict 0 shift 12: nibble 0xa = -6 -> (-6<<12)>>12 = -6 for every sample
  uint8_t a[16] = {0x0c, 0}; std::memset(a + 2, 0xaa, 14); st = {};
  spuDecodeBlock(st, a, o); for (int n = 0; n < 28; n++) assert(o[n] == -6);
  // nibble 1 shift 0 predict 0 -> 1<<12 = 4096 (low nibble first)
  uint8_t b[16] = {0x00, 0}; b[2] = 0x01; st = {}; spuDecodeBlock(st, b, o); assert(o[0] == 4096 && o[1] == 0);
  // predict 1 (60/64): second sample = 0 + (4096*60+32)>>6 = 3840
  uint8_t c[16] = {0x10, 0}; c[2] = 0x01; st = {}; spuDecodeBlock(st, c, o); assert(o[0] == 4096 && o[1] == 3840);
  // invalid predictor index
  uint8_t bad[16] = {0x50, 0}; st = {}; assert(!spuDecodeBlock(st, bad, o).valid && o[5] == 0);
  // clamping and fuzz
  std::mt19937 r(1);
  for (int k = 0; k < 100000; k++) { uint8_t f[16]; for (auto& x : f) x = r(); st = {}; for (int j = 0; j < 20; j++) spuDecodeBlock(st, f, o); }
}
