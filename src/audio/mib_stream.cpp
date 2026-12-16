#include "audio/mib_stream.hpp"
namespace kc {
std::expected<bool, Err> MibStream::readBlock(std::vector<std::vector<int16_t>>& out, uint32_t* invalid) {
  if (next_ >= h_.blocksPerChannel) return false;
  out.resize(h_.channels);
  buf_.resize(h_.blockBytes);
  for (uint32_t c = 0; c < h_.channels; c++) {
    uint64_t off = (uint64_t{next_} * h_.channels + c) * h_.blockBytes;
    if (off > src_.size() || h_.blockBytes > src_.size() - off) return std::unexpected(Err::OutOfRange);
    auto r = src_.readAt(off, buf_.data(), buf_.size());
    if (!r) return std::unexpected(r.error());
    if (*r != buf_.size()) return std::unexpected(Err::Io);
    out[c].resize(samplesPerBlock());
    for (uint32_t i = 0; i < h_.blockBytes / 16; i++)
      if (!spuDecodeBlock(st_[c], &buf_[i * 16ull], &out[c][i * 28ull]).valid && invalid) ++*invalid;
  }
  next_++;
  return true;
}
}
