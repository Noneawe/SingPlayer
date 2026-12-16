#pragma once
#include "media/song_media.hpp"
#include "script/engine.hpp"
#include <SDL3/SDL.h>
#include <memory>
#include <string>
namespace kc {
// The "choose mode" (GameMode) screen, composed from disc assets and the scripts' guides. Virtual size 640x512. Time advances only through
// advance(), so renders are reproducible (used by karaoke-golden). `engine` must already have run startupscript, screenguides and
// registertransitions; `lang` is a string-table name ("polish", ...), English is the fallback.
class ModeScreen {
public:
  static constexpr int kW = 640, kH = 512, kModes = 6;
  static std::unique_ptr<ModeScreen> create(const SongMedia& media, const Engine& engine, SDL_Renderer* ren, const std::string& lang, std::string* error);
  ~ModeScreen();
  void advance(double seconds);
  void select(int i);
  int selected() const;
  const char* modeName(int i) const;
  void draw();
private:
  struct Impl;
  explicit ModeScreen(std::unique_ptr<Impl> i);
  std::unique_ptr<Impl> p_;
};
}
