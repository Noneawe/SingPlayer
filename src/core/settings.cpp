#include "core/settings.hpp"
#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
namespace kc {
std::expected<Settings, Err> parseSettings(std::string_view t) {
  if (t.size() > 4096) return std::unexpected(Err::Format);
  Settings s; bool any = false;
  while (!t.empty()) {
    const size_t nl = t.find('\n'); std::string_view line = t.substr(0, nl); t = nl == std::string_view::npos ? std::string_view{} : t.substr(nl + 1);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    if (line.empty() || line[0] == '#') continue;
    const size_t eq = line.find('='); if (eq == std::string_view::npos) return std::unexpected(Err::Format);
    const std::string_view k = line.substr(0, eq), v = line.substr(eq + 1);
    auto num = [&](int& out, int lo, int hi) { auto r = std::from_chars(v.data(), v.data() + v.size(), out); return r.ec == std::errc() && r.ptr == v.data() + v.size() && out >= lo && out <= hi; };
    int n = 0;
    if (k == "players") { if (!num(s.players, 1, 2)) return std::unexpected(Err::Format); any = true; }
    else if (k == "difficulty") { if (!num(s.difficulty, 0, 2)) return std::unexpected(Err::Format); any = true; }
    else if (k == "mic_swapped") { if (!num(n, 0, 1)) return std::unexpected(Err::Format); s.micSwapped = n == 1; any = true; }
    else if (k == "mic_device") { if (v.size() > 256 || v.find_first_of("\r\n") != std::string_view::npos) return std::unexpected(Err::Format); s.micDevice = std::string(v); any = true; }
  }
  if (!any) return std::unexpected(Err::Format);
  return s;
}
std::string formatSettings(const Settings& s) {
  std::ostringstream o; o << "# karaoke menu settings (no media is ever stored here)\nplayers=" << s.players << "\ndifficulty=" << s.difficulty << "\nmic_swapped=" << (s.micSwapped ? 1 : 0) << "\n";
  if (!s.micDevice.empty()) { std::string d = s.micDevice; for (char& c : d) if (c == '\n' || c == '\r') c = ' '; o << "mic_device=" << d << "\n"; }
  return o.str();
}
std::string settingsPath() {
  const char* x = std::getenv("XDG_CONFIG_HOME"); const char* h = std::getenv("HOME");
  const std::string base = x && *x ? x : (h ? std::string(h) + "/.config" : ".");
  return base + "/karaoke/settings.ini";
}
Settings loadSettings() {
  std::ifstream f(settingsPath()); std::stringstream ss; ss << f.rdbuf();
  auto r = parseSettings(ss.str()); return r ? *r : Settings{};
}
bool saveSettings(const Settings& s) {
  const std::filesystem::path p = settingsPath(); std::error_code ec; std::filesystem::create_directories(p.parent_path(), ec);
  std::ofstream f(p, std::ios::trunc); f << formatSettings(s); return bool(f);
}
}
