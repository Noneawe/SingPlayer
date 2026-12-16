#pragma once
#include "media/song_media.hpp"
#include "media/tx2.hpp"
#include <SDL3/SDL.h>
#include <map>
#include <string>
namespace kc {
struct Tex { SDL_Texture* t = nullptr; int w = 0, h = 0; };
// Sprite sheets (white shapes with alpha, tinted with colour mod) loaded on demand from textures\menuitem.
struct Sheets {
  SDL_Renderer* ren; const SongMedia& m; std::map<std::string, Tex> tex;
  const Tex* get(const std::string& n) {
    auto it = tex.find(n); if (it != tex.end()) return it->second.t ? &it->second : nullptr;
    Tex t; if (auto e = m.eeEntry("textures\\menuitem\\" + n, "tx2")) if (auto img = parseTx2(*e)) {
      auto px = img->rgba(); t.w = int(img->width); t.h = int(img->height);
      t.t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, t.w, t.h);
      if (t.t) { SDL_UpdateTexture(t.t, nullptr, px.data(), t.w * 4); SDL_SetTextureBlendMode(t.t, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(t.t, SDL_SCALEMODE_LINEAR); }
    }
    tex[n] = t; return t.t ? &tex[n] : nullptr;
  }
  ~Sheets() { for (auto& [k, v] : tex) if (v.t) SDL_DestroyTexture(v.t); }
};
}
