#include "script/transition_player.hpp"
#include <cassert>
#include <cmath>
using namespace kc;
static TArg N(double v) { TArg a; a.kind = TArg::Num; a.num = v; return a; }
static TArg S(const char* v) { TArg a; a.kind = TArg::Str; a.str = v; return a; }
static TArg Q(double v) { TArg a; a.kind = TArg::Seq; a.num = v; return a; }
static TArg R(double v) { TArg a; a.kind = TArg::Region; a.num = v; return a; }
static bool near(double a, double b) { return std::fabs(a - b) < 1e-9; }
int main() {
  // The "Splash -> GameMode" shape found on the disc: sound; out; wait + switch; in + notify.
  TransitionDef d; d.events = {{"TriggerSound", {S("ADVANCE")}}, {"TransitionOut", {Q(0)}}, {"WaitFor", {Q(1)}}, {"ScreenSwitch", {}}, {"TransitionIn", {Q(2)}}, {"TransitionNotifyFinished", {Q(0)}}};
  d.sequences = {{0}, {1}, {2, 3}, {4, 5}};
  auto p = planTransition(d, 0.4, 0.5);
  assert(near(p.outStart, 0) && near(p.switchAt, 0.4) && near(p.inStart, 0.4) && near(p.finishAt, 0.9) && near(p.end, 0.9));
  assert(p.sounds.size() == 1 && p.sounds[0].second == "ADVANCE" && near(p.sounds[0].first, 0));
  // Region swipes: seq0 switch after 0.3; seq1 covers region 0 with a Hide swipe (left to right, 0.5 s) at t = 0, then reveals it from the right after the switch.
  TransitionDef w; w.regions = {{"R", 10, 20, 100, 40}};
  w.events = {{"Delay", {N(0.3)}}, {"ScreenSwitch", {}}, {"Swipe", {N(0), N(0), N(0.5), R(0), S("Background")}}, {"HoldThenSwipe", {Q(0), N(1), N(1), N(0.2), R(0), S("Background")}}};
  w.sequences = {{0, 1}, {2, 3}};
  auto q = planTransition(w, 0, 0);
  assert(near(q.switchAt, 0.3));
  assert(coversAt(w, q, 0).empty());                                             // nothing covered at the start
  auto c = coversAt(w, q, 0.25); assert(c.size() == 1 && near(c[0].x, 10) && near(c[0].w, 50) && near(c[0].h, 40) && c[0].colour == "Background");   // half covered from the left
  c = coversAt(w, q, 0.5); assert(c.size() == 1 && near(c[0].w, 100));            // fully covered after the swipe
  c = coversAt(w, q, 0.4); assert(c.size() == 1 && near(c[0].w, 100));            // held until the switch finished (0.3) -> reveal starts at 0.5 (after Hide ended)
  c = coversAt(w, q, 0.6); assert(c.size() == 1 && near(c[0].w, 50) && near(c[0].x, 10));   // reveal right-to-left: origin right, so the remaining cover sits on the left
  assert(coversAt(w, q, 0.8).empty());
  // Cycles and garbage must not hang or crash: self reference, mutual reference, bad region, huge sequence index.
  TransitionDef bad; bad.events = {{"WaitFor", {Q(1)}}, {"WaitFor", {Q(0)}}, {"Swipe", {N(0), N(9), N(1), R(7), S("x")}}, {"Delay", {Q(99), N(-5)}}};
  bad.sequences = {{0}, {1}, {2, 3}}; auto b = planTransition(bad, 1, 1); (void)b; assert(coversAt(bad, b, 0.5).empty());
  assert(planTransition(TransitionDef{}, 0, 0).end == 0);
}
