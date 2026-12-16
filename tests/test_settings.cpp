#include "core/settings.hpp"
#include <cassert>
#include <cstdlib>
#include <filesystem>
using namespace kc;
int main() {
  Settings s; s.players = 2; s.difficulty = 2; s.micDevice = "Sony SingStar USBMIC Analog Stereo"; s.micSwapped = true;
  auto r = parseSettings(formatSettings(s)); assert(r && r->players == 2 && r->difficulty == 2 && r->micDevice == s.micDevice && r->micSwapped);   // round trip
  assert(parseSettings("players=1\nfuture_key=7\n")->players == 1);                                    // unknown keys ignored
  assert(!parseSettings("players=3\n") && !parseSettings("difficulty=-1\n") && !parseSettings("mic_swapped=2\n") && !parseSettings("players=x\n"));
  assert(!parseSettings("") && !parseSettings("# only a comment\n") && !parseSettings("garbage\n"));
  assert(!parseSettings(std::string(5000, 'a')) && !parseSettings("mic_device=" + std::string(300, 'a') + "\n"));
  Settings e; e.micDevice = "a\nb"; auto q = parseSettings(formatSettings(e)); assert(q && q->micDevice == "a b");   // newline never survives into the file
  const auto dir = std::filesystem::temp_directory_path() / "kc_settings_test"; std::filesystem::create_directories(dir);
  setenv("XDG_CONFIG_HOME", dir.c_str(), 1); assert(loadSettings().players == 1);                        // missing file -> defaults
  assert(saveSettings(s) && loadSettings().difficulty == 2 && loadSettings().micSwapped);
  std::filesystem::remove_all(dir);
}
