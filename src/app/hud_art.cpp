#include "app/hud_art.hpp"
#include "app/sheets.hpp"
#include "media/sprites.hpp"
#include <algorithm>
namespace kc {
struct HudArt::Impl {
  const SongMedia* media = nullptr; std::map<std::string, Tex> anims;
  ~Impl() { for (auto& [k, v] : anims) if (v.t) SDL_DestroyTexture(v.t); }
  SDL_Renderer* ren = nullptr; std::unique_ptr<Sheets> sheets; std::map<std::string, Sprite> spr; std::map<std::string, uint32_t> col;
  bool draw(const std::string& name, const SDL_FRect& d, std::array<Uint8, 3> c, Uint8 a, double angle = 0) {
    auto it = spr.find(name); if (it == spr.end()) return false; const Tex* t = sheets->get(it->second.texture); if (!t) return false;
    const SDL_FRect s{float(it->second.u), float(it->second.v), float(it->second.w), float(it->second.h)};
    SDL_SetTextureColorMod(t->t, c[0], c[1], c[2]); SDL_SetTextureAlphaMod(t->t, a);
    return SDL_RenderTextureRotated(ren, t->t, &s, &d, angle, nullptr, SDL_FLIP_NONE);
  }
};
HudArt::HudArt() : p_(std::make_unique<Impl>()) {}
HudArt::~HudArt() = default;
bool HudArt::load(SDL_Renderer* ren, const SongMedia& m) {
  Impl& s = *p_; s.ren = ren; s.media = &m; s.sheets = std::make_unique<Sheets>(Sheets{ren, m, {}});
  if (auto e = m.eeEntry("textures\\textures", "xml")) if (auto v = parseSprites(*e)) for (auto& sp : *v) s.spr[sp.name] = sp;
  if (auto e = m.eeEntry("menustyle\\colours", "xml")) if (auto c = parseColours(*e)) s.col = std::move(*c);
  return s.spr.count("noteOutline_medium_left") && s.spr.count("noteBar_medium_middle") && s.sheets->get("perform05");
}
bool HudArt::animFrame(const std::string& name, float cx, float cy, float size, std::array<Uint8, 3> c, Uint8 a) {
  Impl& s = *p_; auto it = s.anims.find(name);
  if (it == s.anims.end()) {
    Tex t; if (auto e = s.media->eeEntry("textures\\anims\\" + name, "tx2")) if (auto img = parseTx2(*e)) {
      auto px = img->rgba(); t.w = int(img->width); t.h = int(img->height);
      t.t = SDL_CreateTexture(s.ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, t.w, t.h);
      if (t.t) { SDL_UpdateTexture(t.t, nullptr, px.data(), t.w * 4); SDL_SetTextureBlendMode(t.t, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(t.t, SDL_SCALEMODE_NEAREST); }   // the game's SetFilter(false)
    }
    it = s.anims.emplace(name, t).first;
  }
  if (!it->second.t) return false;
  SDL_SetTextureColorMod(it->second.t, c[0], c[1], c[2]); SDL_SetTextureAlphaMod(it->second.t, a);
  const SDL_FRect d{cx - size / 2, cy - size * float(it->second.h) / float(it->second.w) / 2, size, size * float(it->second.h) / float(it->second.w)};
  return SDL_RenderTexture(s.ren, it->second.t, nullptr, &d);
}
bool HudArt::has(const std::string& n) const { return p_->spr.count(n) != 0; }
std::array<Uint8, 3> HudArt::colour(const char* n, std::array<Uint8, 3> def) const {
  auto it = p_->col.find(n); if (it == p_->col.end()) return def;
  return {Uint8(it->second & 255), Uint8(it->second >> 8 & 255), Uint8(it->second >> 16 & 255)};
}
void HudArt::slice3(const std::string& pre, float x0, float x1, float cy, float h, std::array<Uint8, 3> c, Uint8 a) {
  Impl& s = *p_; auto L = s.spr.find(pre + "_left"), M = s.spr.find(pre + "_middle"), R = s.spr.find(pre + "_right");
  if (L == s.spr.end() || M == s.spr.end() || R == s.spr.end() || x1 <= x0) return;
  const float k = h / float(L->second.h), wl = L->second.w * k, wr = R->second.w * k, w = x1 - x0;
  if (w < wl + wr) { const float half = w / 2; s.draw(pre + "_left", {x0, cy - h / 2, half, h}, c, a); s.draw(pre + "_right", {x0 + half, cy - h / 2, half, h}, c, a); return; }
  s.draw(pre + "_left", {x0, cy - h / 2, wl, h}, c, a); s.draw(pre + "_right", {x1 - wr, cy - h / 2, wr, h}, c, a);
  // the middle piece is only a few pixels wide: stretch it (its right/left edges are plain fill)
  const float mh = h * float(M->second.h) / float(L->second.h); s.draw(pre + "_middle", {x0 + wl, cy - mh / 2, w - wl - wr, mh}, c, a);
}
void HudArt::sprite(const std::string& n, float cx, float cy, float w, std::array<Uint8, 3> c, Uint8 a, double ang) {
  auto it = p_->spr.find(n); if (it == p_->spr.end()) return; const float h = w * float(it->second.h) / float(it->second.w);
  p_->draw(n, {cx - w / 2, cy - h / 2, w, h}, c, a, ang);
}
void HudArt::scoreBar(float x0, float x1, float y, float h, double fill, std::array<Uint8, 3> c) {
  Impl& s = *p_; const float k = h / 39.0f; const float cy = y + h / 2;
  auto piece = [&](const char* pre, float xa, float xb, float ph, std::array<Uint8, 3> col, Uint8 a) {
    auto L = s.spr.find(std::string(pre) + "_L"), M = s.spr.find(std::string(pre) + "_M"), R = s.spr.find(std::string(pre) + "_R"); if (L == s.spr.end() || M == s.spr.end() || R == s.spr.end() || xb <= xa) return;
    const float kk = ph / float(L->second.h), wl = L->second.w * kk, wr = R->second.w * kk; if (xb - xa < wl + wr) return;
    s.draw(std::string(pre) + "_L", {xa, cy - ph / 2, wl, ph}, col, a); s.draw(std::string(pre) + "_R", {xb - wr, cy - ph / 2, wr, ph}, col, a);
    s.draw(std::string(pre) + "_M", {xa + wl, cy - ph / 2, xb - xa - wl - wr, ph}, col, a); };
  piece("bar_bckgnd", x0, x1, h, {30, 30, 40}, 190);
  const float inner = 24.0f * k, pad = 8.0f * k, fx = x0 + pad, fw = std::max(0.0, std::min(1.0, fill)) * (x1 - x0 - 2 * pad);
  piece("colour_bar", fx, fx + fw, inner, c, 255);
}
}
