#pragma once
#include "media/song_media.hpp"
#include "script/engine.hpp"
#include <SDL3/SDL.h>
#include <memory>
#include <string>
namespace kc {
// Song picker: a cover carousel (positions from the scripts' guides, order from the "Carousel" subset of export\songlists_N) over the catalog of
// export\songs_N_0 (highest N present). Covers come from export\textures\page_K (tga) at the rectangles of export\covers.xml, held in RAM only.
// Same fixed-step clock convention as ModeScreen. The carousel look (sizes, spacing, dimming) is this project's own reading.
class SongListScreen {
public:
  static std::unique_ptr<SongListScreen> create(const SongMedia& media, const Engine& engine, SDL_Renderer* ren, const std::string& lang, std::string* error);
  ~SongListScreen();
  void advance(double seconds);
  void select(int i);                       // wraps
  int selected() const;
  int count() const;
  uint32_t songId(int i) const;
  std::string songLabel(int i) const;       // "Artist - Title"
  void draw();
private:
  struct Impl;
  explicit SongListScreen(std::unique_ptr<Impl> i);
  std::unique_ptr<Impl> p_;
};
}
