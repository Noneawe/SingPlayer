#pragma once
#include "core/melody.hpp"
#include <vector>
namespace kc {
enum class Difficulty { Easy, Medium, Hard };
// Project-own scoring, NOT equivalent to SingStar's. Per tick of a scored note the singer earns one point (two for Golden):
//  - Normal/Golden: pitch must be voiced and within `tolerance` semitones of the note after folding octaves (octave errors are free).
//  - Rap: any voiced sound counts. Freestyle and rests: never scored, never penalised.
// Score is normalised to 0..10000 over the maximum points of the chosen sentences. Deterministic, no wall-clock input.
struct ScoreTolerance { static double semitones(Difficulty d) { return d == Difficulty::Easy ? 2.0 : d == Difficulty::Medium ? 1.5 : 1.0; } };
class Scorer {
public:
  // singerFilter: empty = all sentences; otherwise only sentences whose Singer equals it or is "Group" (duet part).
  Scorer(const Melody& m, Difficulty d, std::string singerFilter = {});
  // Report the singer's pitch (fractional MIDI, or unvoiced) for tick `tick`. Ticks may arrive in any order; each counts once.
  void addTick(uint32_t tick, bool voiced, double midi);
  uint32_t points() const { return points_; }
  uint32_t maxPoints() const { return max_; }
  uint32_t offered() const { return offered_; }   // points available in the ticks reported so far (hit rate = points/offered)
  uint32_t pointsOf(NoteKind k) const { return kindPts_[size_t(k)]; }   // points earned on Normal / Golden / Rap notes (for the results screen)
  bool hit(uint32_t tick) const { return tick < hit_.size() && hit_[tick]; }   // tick was reported and scored as a hit (for the HUD)
  uint32_t score() const { return max_ ? static_cast<uint32_t>(uint64_t(points_) * 10000 / max_) : 0; }
private:
  struct Slot { int midi; NoteKind kind; };
  std::vector<int16_t> slotOf_;   // per tick: index into slots_, -1 = unscored
  std::vector<Slot> slots_;
  std::vector<bool> done_, hit_;
  uint32_t kindPts_[5] = {0, 0, 0, 0, 0};
  double tol_; uint32_t points_ = 0, max_ = 0, offered_ = 0;
};
}
