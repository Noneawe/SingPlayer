#pragma once
#include <cstddef>
#include <cstdint>
namespace kc {
// PS2 SPU2 / PSX ADPCM ("VAG"): 16-byte block = [predict<<4 | shift][flags][14 data bytes] -> 28 samples.
struct SpuAdpcmState { int32_t h1 = 0, h2 = 0; };
struct SpuBlockInfo { uint8_t predict, shift, flags; bool valid; };
// Decodes one 16-byte block; returns validity (predict index must be 0..4).
SpuBlockInfo spuDecodeBlock(SpuAdpcmState& st, const uint8_t block[16], int16_t out[28]);
}
