#include "media/strings.hpp"
#include <string_view>
namespace kc {
namespace {
void putUtf8(std::string& o, uint32_t c) {
  if (c < 0x80) o += char(c);
  else if (c < 0x800) { o += char(0xC0 | c >> 6); o += char(0x80 | (c & 63)); }
  else if (c < 0x10000) { o += char(0xE0 | c >> 12); o += char(0x80 | ((c >> 6) & 63)); o += char(0x80 | (c & 63)); }
  else { o += char(0xF0 | c >> 18); o += char(0x80 | ((c >> 12) & 63)); o += char(0x80 | ((c >> 6) & 63)); o += char(0x80 | (c & 63)); }
}
}
std::expected<StringTable, Err> parseStringsBytes(const uint8_t* p, size_t n) {
  constexpr size_t kMaxLines = 100000;
  if (n % 2) return std::unexpected(Err::Format);
  size_t i = 0;
  if (n >= 2 && p[0] == 0xFF && p[1] == 0xFE) i = 2;                       // BOM tolerated, none seen
  StringTable t; std::string cur;
  auto flush = [&] { if (!cur.empty() && cur.back() == '\r') cur.pop_back(); t.lines.push_back(std::move(cur)); cur.clear(); };
  for (; i < n; i += 2) {
    uint32_t c = p[i] | p[i + 1] << 8;
    if (c >= 0xD800 && c < 0xDC00) {                                        // high surrogate
      const uint32_t d = i + 3 < n ? p[i + 2] | p[i + 3] << 8 : 0;
      if (d >= 0xDC00 && d < 0xE000) { c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00); i += 2; } else c = 0xFFFD;
    } else if (c >= 0xDC00 && c < 0xE000) c = 0xFFFD;
    if (c == '\n') { if (t.lines.size() >= kMaxLines) return std::unexpected(Err::Format); flush(); }
    else putUtf8(cur, c);
  }
  if (!cur.empty()) flush();                                                 // text after the last LF
  return t;
}
std::expected<StringTable, Err> parseStrings(const IReadOnlySource& s) {
  constexpr uint64_t kMax = 1u << 20;
  const uint64_t sz = s.size();
  if (sz > kMax) return std::unexpected(Err::Format);
  std::vector<uint8_t> b(sz);
  auto r = s.readAt(0, b.data(), b.size());
  if (!r) return std::unexpected(r.error());
  if (*r != sz) return std::unexpected(Err::Io);
  return parseStringsBytes(b.data(), b.size());
}
const std::string* StringTable::byId(const StringIds& ids, const std::string& name) const {
  if (lines.size() != ids.items.size() + 1) return nullptr;
  const uint32_t* n = ids.find(name); return n && *n < lines.size() ? &lines[*n] : nullptr;
}
const uint32_t* StringIds::find(const std::string& name) const { for (auto& it : items) if (it.first == name) return &it.second; return nullptr; }
std::expected<StringIds, Err> parseStringIdsBytes(const uint8_t* p, size_t n) {
  StringIds out; size_t i = 0;
  while (i < n) {
    size_t e = i; while (e < n && p[e] != '\n') e++;
    std::string_view l(reinterpret_cast<const char*>(p) + i, e - i); i = e + 1;
    const size_t eq = l.find('=');
    if (eq == std::string_view::npos) continue;
    auto trim = [](std::string_view v) { while (!v.empty() && (v.front() == ' ' || v.front() == '\t' || v.front() == '\r')) v.remove_prefix(1); while (!v.empty() && (v.back() == ' ' || v.back() == '\t' || v.back() == '\r')) v.remove_suffix(1); return v; };
    const auto name = trim(l.substr(0, eq)), val = trim(l.substr(eq + 1));
    if (name.empty() || name[0] == '-' || name[0] == ';' || val.empty() || val.size() > 9) continue;
    uint32_t v = 0; bool ok = true; for (char c : val) { if (c < '0' || c > '9') { ok = false; break; } v = v * 10 + uint32_t(c - '0'); }
    if (!ok) continue;
    if (out.items.size() >= 100000) return std::unexpected(Err::Format);
    out.items.emplace_back(std::string(name), v);
  }
  return out;
}
std::expected<StringIds, Err> parseStringIds(const IReadOnlySource& s) {
  constexpr uint64_t kMax = 1u << 20; const uint64_t sz = s.size();
  if (sz > kMax) return std::unexpected(Err::Format);
  std::vector<uint8_t> b(sz); auto r = s.readAt(0, b.data(), b.size());
  if (!r) return std::unexpected(r.error());
  if (*r != sz) return std::unexpected(Err::Io);
  return parseStringIdsBytes(b.data(), b.size());
}
}
