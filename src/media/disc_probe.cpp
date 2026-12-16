#include "media/disc_probe.hpp"
#include <cstring>
#include <array>
namespace kc {
std::expected<DiscProbe, Err> probeDisc(const IReadOnlySource& src) {
  constexpr uint64_t S = 2048;
  DiscProbe r; std::array<uint8_t, S> b{};
  if (src.size() >= 17 * S) {
    auto n = src.readAt(16 * S, b.data(), S);
    if (!n) return std::unexpected(n.error());
    if (*n == S && b[0] == 1 && !std::memcmp(&b[1], "CD001", 5) && b[6] == 1) {
      r.iso9660 = true;
      std::string v(reinterpret_cast<char*>(&b[40]), 32);
      while (!v.empty() && v.back() == ' ') v.pop_back();
      r.volumeId = v;
    }
  }
  if (src.size() >= 257 * S) {
    auto n = src.readAt(256 * S, b.data(), S);
    if (!n) return std::unexpected(n.error());
    // UDF Anchor Volume Descriptor Pointer: tag identifier 2 (LE16)
    if (*n == S && b[0] == 2 && b[1] == 0) r.udf = true;
  }
  return r;
}
}
