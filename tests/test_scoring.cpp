#include "audio/pitch_yin.hpp"
#include "core/scoring.hpp"
#include <cassert>
#include <cmath>
#include <random>
#include <vector>
using namespace kc;
static std::vector<float> sine(double hz, double sr, size_t n, double amp = 0.3, double noise = 0) {
  std::mt19937 r(1); std::normal_distribution<double> g(0, 1); std::vector<float> v(n);
  for (size_t i = 0; i < n; i++) v[i] = float(amp * std::sin(2 * M_PI * hz * i / sr) + noise * g(r));
  return v;
}
int main() {
  const double sr = 48000;
  for (double hz : {110.0, 196.0, 261.63, 440.0, 880.0}) {
    auto p = yinEstimate(sine(hz, sr, 4096), sr);
    assert(p.voiced && std::fabs(p.hz - hz) / hz < 0.005);
  }
  { auto p = yinEstimate(sine(440, sr, 4096), sr); assert(std::fabs(p.midi - 69) < 0.1 && p.confidence > 0.9); }
  { auto p = yinEstimate(sine(220, sr, 4096, 0.3, 0.02), sr); assert(p.voiced && std::fabs(p.hz - 220) < 3); }
  assert(!yinEstimate(std::vector<float>(4096, 0.f), sr).voiced);                  // digital silence
  assert(!yinEstimate(sine(440, sr, 4096, 0.001), sr).voiced);                      // below gate
  assert(!yinEstimate(sine(440, sr, 100), sr).voiced);                              // frame too short
  { auto w = sine(0, sr, 4096, 0, 0.3); assert(!yinEstimate(w, sr).voiced); }       // white noise
  { auto s = sine(440, sr, 4096); s[7] = NAN; assert(!yinEstimate(s, sr).voiced); }
  assert(!yinEstimate(sine(440, sr, 4096), 0).voiced && !yinEstimate(sine(440, sr, 4096), sr, 500, 100).voiced);

  Melody m; m.bpm = 120; m.tickSec = 0.0625;
  m.sentences.push_back({"Solo 1", {{0, 4, 0, NoteKind::Rest, ""}, {4, 4, 60, NoteKind::Normal, ""}, {8, 2, 62, NoteKind::Golden, ""}}});
  m.sentences.push_back({"Solo 2", {{10, 2, 64, NoteKind::Normal, ""}, {12, 2, 60, NoteKind::Rap, ""}, {14, 2, 60, NoteKind::Freestyle, ""}}});
  m.totalTicks = 16;
  { Scorer s(m, Difficulty::Medium);  // max = 4 + 2*2 + 2 + 2 = 12
    assert(s.maxPoints() == 12 && s.score() == 0);
    for (uint32_t t = 0; t < 16; t++) { s.addTick(t, true, 60 + 12); }               // wrong for 62/64, right (octave-folded) for 60, rap ok
    assert(s.points() == 4 + 2);                                                  // 4 normal + 2 rap ticks; golden(62) and 64 missed
    assert(s.offered() == 12);
    s.addTick(4, true, 60); assert(s.points() == 6 && s.offered() == 12);                              // duplicate tick ignored
  }
  { Scorer s(m, Difficulty::Hard, "Solo 1"); assert(s.maxPoints() == 4 + 4);      // Solo 2 sentence excluded
    for (uint32_t t = 4; t < 8; t++) { s.addTick(t, true, 60.9); }
    assert(s.points() == 4);   // 0.9 < 1.0
    for (uint32_t t = 8; t < 10; t++) { s.addTick(t, true, 63.2); }
    assert(s.points() == 4);  // 1.2 > 1.0
    assert(s.score() == 5000); }
  { Scorer s(m, Difficulty::Easy); s.addTick(8, true, 63.9); s.addTick(9, false, 0); s.addTick(99, true, 60); s.addTick(10, true, NAN);
    assert(s.points() == 2); }                                                    // 1.9 <= 2.0 golden; unvoiced/OOR/NaN nothing
  { Melody d; d.tickSec = 0.1; d.totalTicks = 3;   // unmarked sentence is shared, marked ones are exclusive
    d.sentences.push_back({"", {{0, 1, 60, NoteKind::Normal, ""}}}); d.sentences.push_back({"Solo 1", {{1, 1, 60, NoteKind::Normal, ""}}}); d.sentences.push_back({"Solo 2", {{2, 1, 60, NoteKind::Normal, ""}}});
    assert(Scorer(d, Difficulty::Easy, "Solo 1").maxPoints() == 2 && Scorer(d, Difficulty::Easy, "Solo 2").maxPoints() == 2 && Scorer(d, Difficulty::Easy).maxPoints() == 3); }
  { Melody e; Scorer s(e, Difficulty::Easy); assert(s.maxPoints() == 0 && s.score() == 0); s.addTick(0, true, 60); }
  { Melody h; h.tickSec = 0.1; h.totalTicks = 2; h.sentences.push_back({"", {{0, 2, 60, NoteKind::Normal, ""}}});   // hit() reflects scored hits only
    Scorer s(h, Difficulty::Easy); s.addTick(0, true, 60); s.addTick(1, true, 63.5); assert(s.hit(0) && !s.hit(1) && !s.hit(99)); }
  { Melody k; k.tickSec = 0.1; k.totalTicks = 3; k.sentences.push_back({"", {{0, 2, 60, NoteKind::Golden, ""}, {2, 1, 60, NoteKind::Normal, ""}}});   // per-kind points add up to the total
    Scorer s(k, Difficulty::Easy); for (uint32_t t = 0; t < 3; t++) s.addTick(t, true, 60);
    assert(s.pointsOf(NoteKind::Golden) == 4 && s.pointsOf(NoteKind::Normal) == 1 && s.pointsOf(NoteKind::Rap) == 0 && s.points() == 5); }
}
