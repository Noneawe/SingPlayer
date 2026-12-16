#include "media/game_font.hpp"
#include <algorithm>
namespace kc {
uint32_t utf8Next(std::string_view s, size_t& i) {
  const uint8_t c = uint8_t(s[i++]);
  int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0; uint32_t cp = n == 3 ? c & 7 : n == 2 ? c & 15 : n == 1 ? c & 31 : c;
  if (c >= 0x80 && n == 0) return 0xFFFD;
  if (i + n > s.size()) { i = s.size(); return 0xFFFD; }
  for (int k = 0; k < n; k++) { const uint8_t d = uint8_t(s[i]); if ((d & 0xC0) != 0x80) return 0xFFFD; cp = cp << 6 | (d & 63); i++; }
  return cp;
}
std::expected<GameFont, Err> GameFont::load(const IReadOnlySource& fnt, const IReadOnlySource& tx2) {
  auto m = parseFnt(fnt); if (!m) return std::unexpected(m.error());
  auto t = parseTx2(tx2); if (!t) return std::unexpected(t.error());
  GameFont f; f.img_ = std::move(*t);
  const uint32_t pitch = m->words[6];
  if (pitch < 4 || pitch > f.img_.height) return std::unexpected(Err::Format);
  f.pitch_ = int(pitch);
  for (auto& g : m->glyphs) {
    const uint32_t col = g.x % f.img_.width, row = g.x / f.img_.width;
    if ((row + 1) * pitch > f.img_.height || col + g.width > f.img_.width) continue;   // cell outside the atlas: ignore
    f.g_[g.code] = {int(col), int(row * pitch), g.width, f.pitch_, 0};
  }
  if (f.g_.empty()) return std::unexpected(Err::Format);
  return f;
}
std::vector<GlyphPlace> GameFont::layout(std::string_view s) const {
  std::vector<GlyphPlace> out; int x = 0;
  for (size_t i = 0; i < s.size();) {
    const uint32_t cp = utf8Next(s, i);
    if (cp == ' ') { x += pitch_ / 3; continue; }
    auto it = g_.find(cp); if (it == g_.end()) continue;
    GlyphPlace p = it->second; p.dx = x; out.push_back(p); x += p.w;
  }
  return out;
}
int GameFont::textWidth(std::string_view s) const {
  int x = 0; for (size_t i = 0; i < s.size();) { const uint32_t cp = utf8Next(s, i); if (cp == ' ') x += pitch_ / 3; else if (auto it = g_.find(cp); it != g_.end()) x += it->second.w; }
  return x;
}
std::vector<uint8_t> GameFont::alphaPlane() const {
  uint8_t a[256]; for (int i = 0; i < 256; i++) a[i] = uint8_t(std::min<uint32_t>(255, (img_.palette[i] >> 24) * 2));
  std::vector<uint8_t> o(img_.index.size()); for (size_t i = 0; i < o.size(); i++) o[i] = a[img_.index[i]];
  return o;
}
}
