#pragma once
#include "media/song_media.hpp"
#include "script/engine.hpp"
#include <SDL3/SDL.h>
#include <memory>
#include <string>
#include <vector>
namespace kc {
// A vertical pick-one list with the game's own title/option strings (by id name, e.g. "SING_ONE_PLAYER"), laid out from the scripts' guides.
// Used for the player-count and difficulty steps. Layout is this project's reading, not the original's. Fixed-step clock not needed (static).
class ChoiceScreen {
public:
  static std::unique_ptr<ChoiceScreen> create(const SongMedia& media, const Engine& engine, SDL_Renderer* ren, const std::string& lang,
                                              const std::string& titleId, const std::vector<std::string>& optionIds, std::string* error);
  ~ChoiceScreen();
  void select(int i);            // wraps
  int selected() const;
  int count() const;
  void draw();
private:
  struct Impl;
  explicit ChoiceScreen(std::unique_ptr<Impl> i);
  std::unique_ptr<Impl> p_;
};
}
