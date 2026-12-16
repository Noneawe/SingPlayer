#pragma once
#include "core/read_only_source.hpp"
#include <string>
#include <string_view>
namespace kc {
// Menu choices that persist between songs (settings only, never any media): player count, difficulty (0 easy, 1 medium, 2 hard), the capture device
// last used and whether the two microphones were swapped (blue on channel 1). Stored as key=value lines in <config>/karaoke/settings.ini.
struct Settings {
  int players = 1, difficulty = 1; std::string micDevice; bool micSwapped = false;
};
std::expected<Settings, Err> parseSettings(std::string_view text);   // <= 4 KiB, unknown keys ignored, bad values rejected
std::string formatSettings(const Settings& s);
std::string settingsPath();                                           // $XDG_CONFIG_HOME or $HOME/.config, + /karaoke/settings.ini
Settings loadSettings();                                              // defaults when the file is missing or invalid
bool saveSettings(const Settings& s);                                 // creates the directory; false on failure
}
