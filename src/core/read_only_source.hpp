#pragma once
#include <cstdint>
#include <cstddef>
#include <string>
#include <expected>
namespace kc {
enum class Err { Io, OutOfRange, Overflow, Open, Format, Unsupported };
// Read-only random access. No write path exists by design (see CLAUDE.md media policy).
class IReadOnlySource {
public:
  virtual ~IReadOnlySource() = default;
  virtual uint64_t size() const = 0;
  virtual std::string identity() const = 0;
  // Returns bytes read (may be short only at end of source); validates offset+len.
  virtual std::expected<size_t, Err> readAt(uint64_t off, void* dst, size_t len) const = 0;
};
}
