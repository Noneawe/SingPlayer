#include "core/melody.hpp"
#include "core/xml_lite.hpp"
#include <charconv>
#include <cmath>
namespace kc {
namespace {
constexpr size_t kMaxNotes = 200000;
constexpr uint64_t kMaxTicks = 1u << 28;
bool yes(const XmlTag& t, std::string_view k) { auto* v = t.get(k); return v && *v == "Yes"; }
template <class T> bool num(const XmlTag& t, std::string_view k, T& out) {
  auto* v = t.get(k); if (!v) return false;
  T x{}; auto r = std::from_chars(v->data(), v->data() + v->size(), x);
  if (r.ec != std::errc() || r.ptr != v->data() + v->size()) return false;
  out = x; return true;
}
int ticksPerBeat(std::string_view r) {
  if (r == "Demisemiquaver") return 8;
  if (r == "Semiquaver") return 4;
  if (r == "Quaver") return 2;
  if (r == "Crotchet") return 1;
  return 0;
}
}
std::expected<Melody, Err> parseMelody(std::string_view xml) {
  std::string conv;
  std::string_view head = xml.substr(0, 200);
  bool latin = head.find("ISO-8859-1") != std::string_view::npos || head.find("iso-8859-1") != std::string_view::npos;
  if (latin) { conv = latin1ToUtf8(xml); xml = conv; }
  else if (head.find("encoding=") != std::string_view::npos && head.find("UTF-8") == std::string_view::npos && head.find("utf-8") == std::string_view::npos)
    return std::unexpected(Err::Unsupported);
  Melody m; XmlScanner sc(xml); XmlTag t; bool root = false, inSentence = false; std::string lastSinger; uint64_t tick = 0; size_t notes = 0;
  while (true) {
    auto r = sc.next(t);
    if (!r) return std::unexpected(r.error());
    if (!*r) break;
    if (t.closing) { if (t.name == "SENTENCE") inSentence = false; continue; }
    if (t.name == "MELODY") {
      double bpm = 0; num(t, "Tempo", bpm);
      auto* res = t.get("Resolution"); int tpb = res ? ticksPerBeat(*res) : 0;
      if (!(bpm >= 20 && bpm <= 400) || tpb == 0) return std::unexpected(Err::Format);
      m.bpm = bpm; m.tickSec = 60.0 / bpm / tpb; root = true;
    } else if (!root) {
      return std::unexpected(Err::Format);
    } else if (t.name == "SENTENCE") {
      if (inSentence) return std::unexpected(Err::Format);
      // Singer is only written where it changes (10 of 94 sentences in duet 26568); unmarked sentences continue the previous singer.
      // A new Part (e.g. "Chorus") without a Singer is assumed shared by both players (unverified assumption, no way to check without the original game).
      MelodySentence s; s.singer = lastSinger;
      if (auto* v = t.get("Singer")) { s.singer = *v; lastSinger = *v; }
      else if (t.get("Part")) { s.singer.clear(); lastSinger.clear(); }
      m.sentences.push_back(std::move(s)); inSentence = !t.selfClosing;
    } else if (t.name == "NOTE") {
      if (m.sentences.empty() || ++notes > kMaxNotes) return std::unexpected(Err::Format);
      uint32_t dur = 0; int midi = 0;
      if (!num(t, "Duration", dur) || dur == 0 || !num(t, "MidiNote", midi) || midi < 0 || midi > 127) return std::unexpected(Err::Format);
      if (tick + dur > kMaxTicks) return std::unexpected(Err::Format);
      NoteKind k = midi == 0 ? NoteKind::Rest : yes(t, "FreeStyle") ? NoteKind::Freestyle : yes(t, "Rap") ? NoteKind::Rap : yes(t, "Bonus") ? NoteKind::Golden : NoteKind::Normal;
      MelodyNote n{static_cast<uint32_t>(tick), dur, midi, k, {}};
      if (auto* v = t.get("Lyric")) n.lyric = *v;
      m.sentences.back().notes.push_back(std::move(n)); tick += dur;
    }
  }
  if (!root || notes == 0) return std::unexpected(Err::Format);
  m.totalTicks = static_cast<uint32_t>(tick);
  return m;
}
}
