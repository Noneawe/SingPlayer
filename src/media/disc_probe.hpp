#pragma once
#include "core/read_only_source.hpp"
namespace kc {
struct DiscProbe {
  bool iso9660 = false, udf = false;
  std::string volumeId;   // ISO9660 PVD volume id, if present
};
// Reads only sector 16 (PVD) and sector 256 (UDF anchor). Metadata only.
std::expected<DiscProbe, Err> probeDisc(const IReadOnlySource& src);
}
