#pragma once
#include "core/read_only_source.hpp"
#include <memory>
#include <string_view>
#include <vector>
namespace kc {
struct UdfEntry { std::string name; bool isDir; uint64_t size; };
// Read-only UDF 1.x reader (type-1 partitions, 2048-byte blocks, short/long/embedded ADs).
// The source must outlive the volume and every file opened from it.
// Descriptor CRCs and tag locations are not verified (tag id + checksum only).
class UdfVolume {
public:
  static std::expected<std::unique_ptr<UdfVolume>, Err> open(const IReadOnlySource& src);
  ~UdfVolume();
  std::expected<std::vector<UdfEntry>, Err> list(std::string_view path) const;
  // Bounded random-access view of one file; reads straight from the source, never copies to disk.
  std::expected<std::unique_ptr<IReadOnlySource>, Err> openFile(std::string_view path) const;
private:
  struct Impl;
  UdfVolume();
  std::unique_ptr<Impl> p_;
};
}
