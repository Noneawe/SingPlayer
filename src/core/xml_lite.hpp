#pragma once
#include "core/read_only_source.hpp"
#include <string_view>
#include <vector>
namespace kc {
struct XmlAttr { std::string_view key; std::string value; };
struct XmlTag {
  std::string_view name;
  bool closing = false, selfClosing = false;
  std::vector<XmlAttr> attrs;
  const std::string* get(std::string_view k) const { for (auto& a : attrs) if (a.key == k) return &a.value; return nullptr; }
};
// Tiny pull scanner for untrusted, well-formed-ish XML: start/end tags and attributes only (no text nodes,
// namespaces or DTDs). Skips comments, CDATA, processing instructions. All lengths bounded; entities decoded in attributes.
class XmlScanner {
public:
  explicit XmlScanner(std::string_view x) : x_(x) {}
  // true = tag produced, false = end of input, error = malformed input. `tag` views into the input.
  std::expected<bool, Err> next(XmlTag& tag);
private:
  std::string_view x_; size_t p_ = 0;
};
std::string xmlDecodeEntities(std::string_view s);
std::string latin1ToUtf8(std::string_view s);
}
