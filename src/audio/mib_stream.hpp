#pragma once
#include "audio/spu_adpcm.hpp"
#include "core/read_only_source.hpp"
#include "media/media_headers.hpp"
#include <vector>
namespace kc {
// Sequential decoder for the interleaved 4-channel MIB layout observed on SCES_550.61:
// block k of channel c lives at (k * channels + c) * blockBytes. Channel history carries across blocks.
// Seeking restarts history at zero (audible only for a few ms; exact decoding needs a start from block 0).
class MibStream {
public:
  MibStream(const IReadOnlySource& mib, const MihHeader& h) : src_(mib), h_(h), st_(h.channels) {}
  uint32_t samplesPerBlock() const { return h_.blockBytes / 16 * 28; }
  uint32_t blocks() const { return h_.blocksPerChannel; }
  void seekBlock(uint32_t k) { next_ = k; for (auto& s : st_) s = {}; }
  // Decodes the next block of every channel: out[c] gets samplesPerBlock() samples. Returns false at end.
  std::expected<bool, Err> readBlock(std::vector<std::vector<int16_t>>& out, uint32_t* invalidBlocks = nullptr);
private:
  const IReadOnlySource& src_; MihHeader h_; std::vector<SpuAdpcmState> st_; uint32_t next_ = 0; std::vector<uint8_t> buf_;
};
}
