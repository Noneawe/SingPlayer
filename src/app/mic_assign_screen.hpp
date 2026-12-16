#pragma once
#include "media/song_media.hpp"
#include "script/engine.hpp"
#include <SDL3/SDL.h>
#include <array>
#include <memory>
#include <string>
namespace kc {
// Microphone assignment: opens the capture device that looks like the SingStar USB adapter (name contains "SingStar" or "USBMIC"; else the
// first capture device), shows live per-channel levels labelled with the game's own "blue/red microphone" strings, and assigns players to channels.
// Audio is only measured (level in dBFS) in RAM, never stored. Default convention: blue = channel 0, red = channel 1 (blue observed on
// the user's adapter; red not yet observed, it was unplugged). Left/Right swaps the two channels. Layout is this project's own.
class MicAssignScreen {
public:
  static constexpr double kActiveDb = -45;   // measured noise floor of an idle channel was about -60 dBFS
  // openDevice=false: no audio, levels are fed with setLevelsForTest (golden renders).
  static std::unique_ptr<MicAssignScreen> create(const SongMedia& media, const Engine& engine, SDL_Renderer* ren, const std::string& lang, int players, bool openDevice, std::string* error);
  ~MicAssignScreen();
  void advance(double seconds);          // pulls audio, updates meters
  void swap();                           // exchange which channel is blue/red
  void setLevelsForTest(double db0, double db1);
  int channelOf(int player) const;       // capture channel for player 0 (blue) / 1 (red)
  bool active(int channel) const;
  int channels() const;
  const std::string& deviceName() const; // empty: no capture device
  void draw();
private:
  struct Impl;
  explicit MicAssignScreen(std::unique_ptr<Impl> i);
  std::unique_ptr<Impl> p_;
};
}
