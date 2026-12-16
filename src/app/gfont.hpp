#pragma once
#include "media/game_font.hpp"
#include "media/song_media.hpp"
#include <SDL3/SDL.h>
#include <optional>
#include <string>
// Game font from the disc, glyph atlas as a GPU/RAM texture only. Text is drawn from the atlas with colour modulation.
struct GFont {
  std::optional<kc::GameFont> f; SDL_Texture* tex = nullptr;
  bool load(SDL_Renderer* ren, const kc::SongMedia& m, const char* name) {
    auto fe = m.eeEntry(std::string("font\\") + name, "fnt"), te = m.eeEntry(std::string("font\\") + name, "tx2");
    if (!fe || !te) return false;
    auto g = kc::GameFont::load(*fe, *te); if (!g) return false;
    auto a = g->alphaPlane(); std::vector<uint32_t> px(a.size()); for (size_t i = 0; i < a.size(); i++) px[i] = 0x00ffffffu | uint32_t(a[i]) << 24;
    tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, g->atlasWidth(), g->atlasHeight());
    if (!tex) return false;
    SDL_UpdateTexture(tex, nullptr, px.data(), g->atlasWidth() * 4); SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_LINEAR);
    f = std::move(*g); return true;
  }
  ~GFont() { if (tex) SDL_DestroyTexture(tex); }
  float width(const std::string& t, float scale) const { return f ? f->textWidth(t) * scale : 0; }
  void draw(SDL_Renderer* ren, const std::string& t, float x, float y, float scale, Uint8 r, Uint8 g, Uint8 b) const {
    if (!f) return;
    SDL_SetTextureColorMod(tex, r, g, b);
    for (auto& p : f->layout(t)) { // inset by half an atlas pixel so linear filtering never samples the neighbouring glyph
      SDL_FRect src{p.sx + 0.5f, p.sy + 0.5f, p.w - 1.f, p.h - 1.f}, dst{x + (p.dx + 0.5f) * scale, y + 0.5f * scale, (p.w - 1.f) * scale, (p.h - 1.f) * scale}; SDL_RenderTexture(ren, tex, &src, &dst); }
  }
};
