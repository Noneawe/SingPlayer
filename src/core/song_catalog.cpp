#include "core/song_catalog.hpp"
#include "core/xml_lite.hpp"
#include <charconv>
namespace kc {
namespace {
constexpr size_t kMaxSongs = 100000;
template <class T> void num(const XmlTag& t, std::string_view k, T& out) {
  if (auto* v = t.get(k)) { T x{}; auto r = std::from_chars(v->data(), v->data() + v->size(), x); if (r.ec == std::errc()) out = x; }
}
}
std::expected<std::vector<SongInfo>, Err> parseSongSet(std::string_view xml) {
  std::vector<SongInfo> out; SongInfo cur; bool in = false, sawRoot = false;
  XmlScanner sc(xml); XmlTag t;
  while (true) {
    auto r = sc.next(t);
    if (!r) return std::unexpected(r.error());
    if (!*r) break;
    if (t.closing) { if (t.name == "SONG" && in) { out.push_back(std::move(cur)); cur = {}; in = false; } continue; }
    if (t.name == "SONG_SET") sawRoot = true;
    if (t.name == "SONG") {
      if (in || out.size() >= kMaxSongs) return std::unexpected(Err::Format);
      cur = {}; in = true;
      num(t, "ID", cur.id);
      if (auto* v = t.get("TITLE")) cur.title = *v;
      if (auto* v = t.get("PERFORMANCE_NAME")) cur.artist = *v;
      if (auto* v = t.get("PERFORMANCE_TYPE")) cur.performanceType = *v;
      if (t.selfClosing) { out.push_back(std::move(cur)); cur = {}; in = false; }
    } else if (in) {
      if (t.name == "VIDEO") num(t, "LENGTH", cur.durationSec);
      else if (t.name == "TEMPO") num(t, "BPM", cur.bpm);
      else if (t.name == "INFO") { num(t, "YEAR", cur.year); if (auto* v = t.get("GENRE")) cur.genre = *v; }
      else if (t.name == "DUET") cur.duet = true;
    }
  }
  if (in || !sawRoot) return std::unexpected(Err::Format);
  return out;
}
}
