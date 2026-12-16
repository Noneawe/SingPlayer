#include "core/scoring.hpp"
#include <cmath>
namespace kc {
Scorer::Scorer(const Melody& m, Difficulty d, std::string who) : tol_(ScoreTolerance::semitones(d)) {
  slotOf_.assign(m.totalTicks, -1); done_.assign(m.totalTicks, false); hit_.assign(m.totalTicks, false);
  for (auto& s : m.sentences) {
    if (!who.empty() && !s.singer.empty() && s.singer != who && s.singer != "Group") continue;   // unmarked (before any Singer tag) = shared
    for (auto& n : s.notes) {
      if (n.kind == NoteKind::Rest || n.kind == NoteKind::Freestyle) continue;
      if (slots_.size() >= INT16_MAX) break;
      slots_.push_back({n.midi, n.kind});
      for (uint32_t t = n.startTick; t < n.startTick + n.durTick && t < m.totalTicks; t++) {
        slotOf_[t] = static_cast<int16_t>(slots_.size() - 1);
        max_ += n.kind == NoteKind::Golden ? 2 : 1;
      }
    }
  }
}
void Scorer::addTick(uint32_t tick, bool voiced, double midi) {
  if (tick >= slotOf_.size() || slotOf_[tick] < 0 || done_[tick]) return;
  done_[tick] = true;
  offered_ += slots_[slotOf_[tick]].kind == NoteKind::Golden ? 2 : 1;
  if (!voiced || !std::isfinite(midi)) return;
  const Slot& s = slots_[slotOf_[tick]];
  if (s.kind != NoteKind::Rap) {
    double diff = std::fmod(std::fabs(midi - s.midi), 12.0); diff = std::min(diff, 12.0 - diff);
    if (diff > tol_) return;
  }
  const uint32_t add = s.kind == NoteKind::Golden ? 2 : 1; points_ += add; kindPts_[size_t(s.kind)] += add; hit_[tick] = true;
}
}
