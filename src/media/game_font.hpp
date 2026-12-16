#pragma once
#include "media/fnt.hpp"
#include "media/tx2.hpp"
#include <map>
#include <string_view>
namespace kc {
// A SingStar game font: metrics (.fnt) + glyph atlas (.tx2). Line pitch = fnt word[6] (checked on the 30pt and 16pt fonts:
// ink bands start every 27 / 26 rows). Glyph cell = (x % atlasWidth, (x / atlasWidth) * pitch), `width` wide, `pitch` high.
// Everything lives in RAM; nothing is written anywhere.
struct GlyphPlace { int sx, sy, w, h, dx; };           // source rect in the atlas and the x offset from the text origin
class GameFont {
public:
  static std::expected<GameFont, Err> load(const IReadOnlySource& fnt, const IReadOnlySource& tx2);
  int lineHeight() const { return pitch_; }
  int textWidth(std::string_view utf8) const;
  std::vector<GlyphPlace> layout(std::string_view utf8) const;   // unknown code points are skipped; space = pitch/3
  int atlasWidth() const { return img_.width; }
  int atlasHeight() const { return img_.height; }
  std::vector<uint8_t> alphaPlane() const;                       // width*height coverage 0..255 (palette alpha, 0x80 = opaque)
private:
  Tx2Image img_; int pitch_ = 0; std::map<uint32_t, GlyphPlace> g_;
};
// Decode one UTF-8 code point; invalid bytes give U+FFFD and advance by one.
uint32_t utf8Next(std::string_view s, size_t& i);
}
