#include "media/media_headers.hpp"
#include <array>
#include <cstring>
namespace kc {
namespace {
uint32_t le32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>(p[3]) << 24; }
uint16_t le16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | p[1] << 8); }
constexpr uint32_t kMaxFrames = 1u << 20;
template <size_t N> std::expected<std::array<uint8_t, N>, Err> head(const IReadOnlySource& s) {
  std::array<uint8_t, N> b{};
  if (s.size() < N) return std::unexpected(Err::Format);
  auto r = s.readAt(0, b.data(), N);
  if (!r) return std::unexpected(r.error());
  if (*r != N) return std::unexpected(Err::Io);
  return b;
}
}
std::expected<IpuHeader, Err> parseIpuHeader(const IReadOnlySource& s) {
  auto b = head<16>(s); if (!b) return std::unexpected(b.error());
  if (std::memcmp(b->data(), "ipum", 4) != 0) return std::unexpected(Err::Unsupported);
  IpuHeader h{le32(&(*b)[4]), le16(&(*b)[8]), le16(&(*b)[10]), le32(&(*b)[12])};
  // observed: payloadSize + 8 == container size
  if (uint64_t{h.payloadSize} + 8 != s.size() || !h.width || !h.height || !h.frames || h.frames > kMaxFrames) return std::unexpected(Err::Format);
  return h;
}
std::expected<IpuIndex, Err> parseIpuIndex(const IReadOnlySource& s) {
  auto b = head<20>(s); if (!b) return std::unexpected(b.error());
  if (std::memcmp(b->data(), "IPUX", 4) != 0) return std::unexpected(Err::Unsupported);
  IpuIndex x{le32(&(*b)[4]), le32(&(*b)[8]), le32(&(*b)[12]), le32(&(*b)[16]), {}};
  // observed: headerSize 20, payloadSize == size - 20 == 4 * frames
  if (x.headerSize != 20 || x.frames == 0 || x.frames > kMaxFrames || uint64_t{x.payloadSize} + x.headerSize != s.size() || uint64_t{x.frames} * 4 != x.payloadSize)
    return std::unexpected(Err::Format);
  std::vector<uint8_t> raw(x.payloadSize);
  auto r = s.readAt(x.headerSize, raw.data(), raw.size());
  if (!r) return std::unexpected(r.error());
  if (*r != raw.size()) return std::unexpected(Err::Io);
  x.offsets.resize(x.frames);
  for (uint32_t i = 0; i < x.frames; i++) {
    x.offsets[i] = le32(&raw[i * 4ull]);
    if (i && x.offsets[i] <= x.offsets[i - 1]) return std::unexpected(Err::Format);  // strictly increasing
  }
  return x;
}
std::expected<MihHeader, Err> parseMih(const IReadOnlySource& s) {
  auto b = head<64>(s); if (!b) return std::unexpected(b.error());
  const uint8_t* p = b->data();
  MihHeader h{le32(p), le32(p + 4), le32(p + 8), le32(p + 12), le32(p + 16), le32(p + 20), {le32(p + 28), le32(p + 32), le32(p + 36), le32(p + 40)}};
  if (h.headerSize != 64 || s.size() != 64 || h.channels == 0 || h.channels > 8 || h.blockBytes == 0 || h.blockBytes % 16 || h.sampleRate < 8000 || h.sampleRate > 96000 || h.blocksPerChannel == 0)
    return std::unexpected(Err::Format);
  return h;
}
}
