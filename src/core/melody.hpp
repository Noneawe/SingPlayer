#pragma once
#include "core/read_only_source.hpp"
#include <string_view>
#include <vector>
namespace kc {
enum class NoteKind { Rest, Normal, Golden, Rap, Freestyle };
struct MelodyNote {
  uint32_t startTick, durTick;
  int midi;           // as stored; 0 for rests
  NoteKind kind;
  std::string lyric;  // in memory only, never persisted
};
struct MelodySentence { std::string singer; std::vector<MelodyNote> notes; };
struct Melody {
  double bpm = 0, tickSec = 0;   // tickSec = duration of one resolution step
  uint32_t totalTicks = 0;
  std::vector<MelodySentence> sentences;
  double tickToSec(uint64_t t) const { return t * tickSec; }
};
// Parses a SingStar <MELODY> document (ISO-8859-1 or UTF-8). Time is cumulative over notes in document order.
std::expected<Melody, Err> parseMelody(std::string_view xml);
}
