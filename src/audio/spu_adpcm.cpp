#include "audio/spu_adpcm.hpp"
#include <algorithm>
namespace kc {
namespace {
constexpr int kF0[5] = {0, 60, 115, 98, 122};
constexpr int kF1[5] = {0, 0, -52, -55, -60};
}
SpuBlockInfo spuDecodeBlock(SpuAdpcmState& st, const uint8_t b[16], int16_t out[28]) {
  SpuBlockInfo i{static_cast<uint8_t>(b[0] >> 4), static_cast<uint8_t>(b[0] & 15), b[1], true};
  if (i.predict > 4) { i.valid = false; std::fill(out, out + 28, int16_t{0}); return i; }
  // shift values above 12 behave as 9 in hardware; keep that documented quirk
  int shift = i.shift > 12 ? 9 : i.shift;
  for (int n = 0; n < 28; n++) {
    int nib = (b[2 + n / 2] >> (n % 2 ? 4 : 0)) & 15;
    int32_t s = static_cast<int16_t>(nib << 12) >> shift;
    s += (st.h1 * kF0[i.predict] + st.h2 * kF1[i.predict] + 32) >> 6;
    s = std::clamp(s, -32768, 32767);
    st.h2 = st.h1; st.h1 = s; out[n] = static_cast<int16_t>(s);
  }
  return i;
}
}
