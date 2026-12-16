#pragma once
#include "media/song_media.hpp"
#include <SDL3/SDL.h>
#include <array>
#include <memory>
#include <string>
namespace kc {
// End-of-song results: per player the note / golden / rap points, the total (0..10000, this project's scoring, not SingStar's), a stacked score bar,
// a rank icon (the disc's rank_icon_1..9 movies) with the game's rating text, and star animations (textures\anims\star0..8) for high ranks.
// Strings, fonts, colours (colourset Score* names) and artwork come from the disc; the layout is this project's reading of scripts\ui\soloscore
// and scorecommon (title left, score rows, vertical bar ~70x300 at x~375, rank region), the rank thresholds are its own. Virtual size 640x512,
// time advances only through advance() (numbers and bars count up over ~1.6 s).
struct ResultsData {
  struct Player { std::string name; uint32_t notes = 0, golden = 0, rap = 0, maxPoints = 0, score = 0; };   // points per kind, max points, total 0..10000
  int players = 1; Player p[2]; std::string song;                                                         // song: "Artist - Title" (display only)
};
class ResultsScreen {
public:
  static constexpr int kW = 640, kH = 512;
  static int rankFor(uint32_t score);                 // 0..8 (Tone Deaf .. SingStar)
  static std::unique_ptr<ResultsScreen> create(const SongMedia& media, SDL_Renderer* ren, const std::string& lang, const ResultsData& data, std::string* error);
  ~ResultsScreen();
  void advance(double seconds);
  double time() const;
  void draw();
private:
  struct Impl;
  explicit ResultsScreen(std::unique_ptr<Impl> i);
  std::unique_ptr<Impl> p_;
};
}
