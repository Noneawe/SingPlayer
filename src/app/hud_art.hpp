#pragma once
#include "media/song_media.hpp"
#include <SDL3/SDL.h>
#include <array>
#include <map>
#include <memory>
#include <string>
namespace kc {
// The disc's own singing-HUD artwork (textures\menuitem\perform05, performancebar_icn; rects from textures\textures; colours from
// menustyle\colours: NoteP1Bar, NoteTargetBar, Player1TotalScore ...). Textures are white shapes tinted at draw time, held in RAM only.
// How the pieces are layered/animated is this project's reading of the assets, not a copy of the original's code.
class HudArt {
public:
  HudArt();
  ~HudArt();
  bool load(SDL_Renderer* ren, const SongMedia& media);       // false: artwork unavailable (caller falls back to plain shapes)
  std::array<Uint8, 3> colour(const char* name, std::array<Uint8, 3> def) const;
  // Three-part stretchable piece "<prefix>_left/_middle/_right" (e.g. noteOutline_medium) centred on cy, spanning x0..x1, drawn `h` tall.
  void slice3(const std::string& prefix, float x0, float x1, float cy, float h, std::array<Uint8, 3> c, Uint8 alpha);
  // Single sprite centred at (cx, cy), scaled to width w (height keeps the aspect).
  void sprite(const std::string& name, float cx, float cy, float w, std::array<Uint8, 3> c, Uint8 alpha, double angleDeg = 0);
  // Horizontal score bar: dark 3-part background across x0..x1 at y, coloured fill 0..1 inside it. Returns the inner height drawn.
  void scoreBar(float x0, float x1, float y, float h, double fill, std::array<Uint8, 3> c);
  // One frame of a sprite-sheet animation ("textures\\anims\\<name>", 64x64, loaded on demand into RAM), drawn centred at (cx, cy), `size` px wide.
  // Returns false when the frame does not exist/decode.
  bool animFrame(const std::string& name, float cx, float cy, float size, std::array<Uint8, 3> c, Uint8 alpha);
  bool has(const std::string& name) const;
private:
  struct Impl;
  std::unique_ptr<Impl> p_;
};
}
