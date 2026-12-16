#pragma once
#include "core/read_only_source.hpp"
namespace kc {
// Bounded read-only window [off, off+len) over a parent source. The parent must outlive the view.
class SubSource final : public IReadOnlySource {
  const IReadOnlySource& p_; uint64_t off_, len_; std::string id_;
public:
  SubSource(const IReadOnlySource& p, uint64_t off, uint64_t len, std::string id) : p_(p), off_(off), len_(len), id_(std::move(id)) {}
  uint64_t size() const override { return len_; }
  std::string identity() const override { return p_.identity() + "#" + id_; }
  std::expected<size_t, Err> readAt(uint64_t o, void* dst, size_t n) const override {
    if (o > len_ || n > len_ - o) return std::unexpected(Err::OutOfRange);
    return p_.readAt(off_ + o, dst, n);
  }
};
}
