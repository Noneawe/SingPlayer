#include "media/sprites.hpp"
#include <cstdlib>
#include <string_view>
namespace kc {
namespace {
std::string_view attr(std::string_view tag, std::string_view key) {   // value of key="..." (key must be preceded by a space)
  for (size_t pos = 0; (pos = tag.find(key, pos)) != std::string_view::npos; pos += key.size()) {
    if (pos == 0 || tag[pos - 1] != ' ' || pos + key.size() + 2 > tag.size() || tag[pos + key.size()] != '=' || tag[pos + key.size() + 1] != '"') continue;
    const size_t a = pos + key.size() + 2, b = tag.find('"', a); if (b == std::string_view::npos) return {};
    return tag.substr(a, b - a);
  }
  return {};
}
bool num(std::string_view v, int& out) { if (v.empty() || v.size() > 9) return false; char b[16]; v.copy(b, v.size()); b[v.size()] = 0; char* e; const long x = std::strtol(b, &e, 10); if (*e) return false; out = int(x); return true; }
}
std::expected<std::vector<Sprite>, Err> parseSpritesBytes(const char* p, size_t n) {
  std::string_view s(p, n); std::vector<Sprite> out;
  for (size_t pos = 0; (pos = s.find("<TPAGE_BIT", pos)) != std::string_view::npos;) {
    const size_t end = s.find('>', pos); if (end == std::string_view::npos) return std::unexpected(Err::Format);
    const std::string_view tag = s.substr(pos, end - pos); pos = end;
    const auto name = attr(tag, "NAME"), tex = attr(tag, "TEXTURE"); if (name.empty() || tex.empty()) continue;
    Sprite sp; sp.name = name; sp.texture = tex;
    if (!num(attr(tag, "U"), sp.u) || !num(attr(tag, "V"), sp.v) || !num(attr(tag, "WIDTH"), sp.w) || !num(attr(tag, "HEIGHT"), sp.h)) return std::unexpected(Err::Format);
    num(attr(tag, "OX"), sp.ox); num(attr(tag, "OY"), sp.oy);
    if (sp.w == 0 || sp.h == 0) continue;   // placeholder entries on the disc have an empty rectangle
    if (sp.w < 0 || sp.h < 0 || sp.u < 0 || sp.v < 0 || sp.w > 4096 || sp.h > 4096) return std::unexpected(Err::Format);
    if (out.size() >= 20000) return std::unexpected(Err::Format);
    out.push_back(std::move(sp));
  }
  return out;
}
std::expected<std::vector<Sprite>, Err> parseSprites(const IReadOnlySource& s) {
  if (s.size() > (4u << 20)) return std::unexpected(Err::Format);
  std::string b(s.size(), '\0'); auto r = s.readAt(0, b.data(), b.size()); if (!r) return std::unexpected(r.error()); if (*r != b.size()) return std::unexpected(Err::Io);
  return parseSpritesBytes(b.data(), b.size());
}
std::expected<std::map<std::string, uint32_t>, Err> parseColoursBytes(const char* p, size_t n) {
  std::string_view s(p, n); std::map<std::string, uint32_t> out;
  for (size_t pos = 0; (pos = s.find("<COLOUR ", pos)) != std::string_view::npos;) {
    const size_t end = s.find('>', pos); if (end == std::string_view::npos) return std::unexpected(Err::Format);
    const std::string_view tag = s.substr(pos, end - pos); pos = end;
    const auto name = attr(tag, "NAME"); int r, g, b, a = 255;
    if (name.empty() || !num(attr(tag, "RED"), r) || !num(attr(tag, "GREEN"), g) || !num(attr(tag, "BLUE"), b)) return std::unexpected(Err::Format);
    num(attr(tag, "ALPHA"), a);
    if (r < 0 || r > 255 || g < 0 || g > 255 || b < 0 || b > 255 || a < 0 || a > 255 || out.size() >= 5000) return std::unexpected(Err::Format);
    out[std::string(name)] = uint32_t(r) | uint32_t(g) << 8 | uint32_t(b) << 16 | uint32_t(a) << 24;
  }
  return out;
}
std::expected<std::map<std::string, uint32_t>, Err> parseColours(const IReadOnlySource& s) {
  if (s.size() > (1u << 20)) return std::unexpected(Err::Format);
  std::string b(s.size(), '\0'); auto r = s.readAt(0, b.data(), b.size()); if (!r) return std::unexpected(r.error()); if (*r != b.size()) return std::unexpected(Err::Io);
  return parseColoursBytes(b.data(), b.size());
}
}
