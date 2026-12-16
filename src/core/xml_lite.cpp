#include "core/xml_lite.hpp"
#include <charconv>
namespace kc {
namespace {
constexpr size_t kMaxTag = 8192, kMaxAttrs = 64;
void putUtf8(std::string& o, uint32_t c) {
  if (c < 0x80) o += static_cast<char>(c);
  else if (c < 0x800) { o += static_cast<char>(0xC0 | c >> 6); o += static_cast<char>(0x80 | (c & 63)); }
  else if (c < 0x10000) { o += static_cast<char>(0xE0 | c >> 12); o += static_cast<char>(0x80 | ((c >> 6) & 63)); o += static_cast<char>(0x80 | (c & 63)); }
  else { o += static_cast<char>(0xF0 | c >> 18); o += static_cast<char>(0x80 | ((c >> 12) & 63)); o += static_cast<char>(0x80 | ((c >> 6) & 63)); o += static_cast<char>(0x80 | (c & 63)); }
}
}
std::string xmlDecodeEntities(std::string_view s) {
  std::string o;
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] != '&') { o += s[i]; continue; }
    size_t e = s.find(';', i);
    if (e == std::string_view::npos || e - i > 10) { o += s[i]; continue; }
    std::string_view n = s.substr(i + 1, e - i - 1);
    if (n == "amp") o += '&'; else if (n == "lt") o += '<'; else if (n == "gt") o += '>';
    else if (n == "quot") o += '"'; else if (n == "apos") o += '\'';
    else if (n.size() > 1 && n[0] == '#') {
      uint32_t c = 0; bool hex = n[1] == 'x';
      auto r = std::from_chars(n.data() + 1 + hex, n.data() + n.size(), c, hex ? 16 : 10);
      if (r.ec != std::errc() || r.ptr != n.data() + n.size() || c == 0 || c > 0x10FFFF || (c >= 0xD800 && c < 0xE000)) { o += s[i]; continue; }
      putUtf8(o, c);
    } else { o += s[i]; continue; }
    i = e;
  }
  return o;
}
std::string latin1ToUtf8(std::string_view s) {
  std::string o; o.reserve(s.size() + s.size() / 8);
  for (unsigned char c : s) putUtf8(o, c);
  return o;
}
std::expected<bool, Err> XmlScanner::next(XmlTag& t) {
  while (true) {
    p_ = x_.find('<', p_);
    if (p_ == std::string_view::npos) return false;
    if (x_.compare(p_, 4, "<!--") == 0) { size_t e = x_.find("-->", p_ + 4); if (e == std::string_view::npos) return std::unexpected(Err::Format); p_ = e + 3; continue; }
    if (x_.compare(p_, 9, "<![CDATA[") == 0) { size_t e = x_.find("]]>", p_); if (e == std::string_view::npos) return std::unexpected(Err::Format); p_ = e + 3; continue; }
    size_t e = x_.find('>', p_);
    if (e == std::string_view::npos || e - p_ > kMaxTag) return std::unexpected(Err::Format);
    std::string_view tag = x_.substr(p_ + 1, e - p_ - 1);
    p_ = e + 1;
    if (tag.empty() || tag[0] == '?' || tag[0] == '!') continue;
    t = {};
    if (tag[0] == '/') { t.closing = true; tag.remove_prefix(1); }
    t.selfClosing = !tag.empty() && tag.back() == '/';
    size_t ne = tag.find_first_of(" \t\r\n/");
    t.name = tag.substr(0, ne);
    size_t i = ne == std::string_view::npos ? tag.size() : ne;
    while (i < tag.size()) {
      while (i < tag.size() && (tag[i] == ' ' || tag[i] == '\t' || tag[i] == '\r' || tag[i] == '\n' || tag[i] == '/')) i++;
      if (i >= tag.size()) break;
      size_t ke = tag.find('=', i);
      if (ke == std::string_view::npos) return std::unexpected(Err::Format);
      std::string_view key = tag.substr(i, ke - i);
      while (!key.empty() && key.back() == ' ') key.remove_suffix(1);
      size_t q = ke + 1;
      while (q < tag.size() && tag[q] == ' ') q++;
      if (q >= tag.size() || (tag[q] != '"' && tag[q] != '\'')) return std::unexpected(Err::Format);
      size_t qe = tag.find(tag[q], q + 1);
      if (qe == std::string_view::npos || t.attrs.size() >= kMaxAttrs) return std::unexpected(Err::Format);
      t.attrs.push_back({key, xmlDecodeEntities(tag.substr(q + 1, qe - q - 1))});
      i = qe + 1;
    }
    return true;
  }
}
}
