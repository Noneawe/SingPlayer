#include "script/transition_player.hpp"
#include <algorithm>
namespace kc {
namespace {
const TArg* arg(const TEvent& e, size_t i) { return i < e.args.size() ? &e.args[i] : nullptr; }
double numArg(const TEvent& e, size_t i) { auto a = arg(e, i); return a && a->kind == TArg::Num ? a->num : 0; }
int refArg(const TEvent& e, size_t i, TArg::Kind k) { auto a = arg(e, i); return a && a->kind == k ? int(a->num) : -1; }
std::string strArg(const TEvent& e, size_t i) { auto a = arg(e, i); return a && a->kind == TArg::Str ? a->str : std::string(); }
bool isSwipeLike(const std::string& n) { return n == "Swipe" || n == "HideThenSwipe" || n == "HoldThenSwipe" || n == "WaitThenSwipe"; }
}
TransitionPlan planTransition(const TransitionDef& d, double outS, double inS) {
  TransitionPlan p; const size_t n = d.sequences.size();
  std::vector<double> done(n, -1); std::vector<double> evStart(d.events.size(), -1), evEnd(d.events.size(), -1);
  // Resolve in passes: a sequence completes when every sequence its events wait for has completed (cycles: dependency ignored on the last pass).
  for (size_t pass = 0; pass <= n + 1; pass++) {
    const bool force = pass == n + 1;
    for (size_t s = 0; s < n; s++) {
      if (done[s] >= 0) continue;
      double t = 0; bool ok = true;
      for (int ei : d.sequences[s]) {
        const TEvent& e = d.events[size_t(ei)]; double start = t;
        for (auto& a : e.args) if (a.kind == TArg::Seq && size_t(a.num) != s && size_t(a.num) < n) { if (done[size_t(a.num)] < 0 && !force) { ok = false; break; } start = std::max(start, std::max(0.0, done[size_t(a.num)])); }
        if (!ok) break;
        double dur = 0;
        if (e.name == "TransitionOut") dur = outS; else if (e.name == "TransitionIn") dur = inS; else if (e.name == "Delay") dur = numArg(e, 0);
        else if (e.name == "Swipe") dur = numArg(e, 2); else if (isSwipeLike(e.name)) dur = numArg(e, 3);
        evStart[size_t(ei)] = start; evEnd[size_t(ei)] = start + std::max(0.0, dur); t = evEnd[size_t(ei)];
      }
      if (ok) done[s] = t;
    }
  }
  for (size_t s = 0; s < n; s++) {
    int pendingHide = -1; double pendingStart = 0, pendingUntil = 0;
    for (int ei : d.sequences[s]) {
      const TEvent& e = d.events[size_t(ei)]; const double st = std::max(0.0, evStart[size_t(ei)]), en = std::max(0.0, evEnd[size_t(ei)]);
      p.end = std::max(p.end, en);
      if (e.name == "TriggerSound" || e.name.rfind("Trigger", 0) == 0) p.sounds.emplace_back(st, strArg(e, 0).empty() ? e.name : strArg(e, 0));
      else if (e.name == "TransitionOut" && p.outStart < 0) p.outStart = st;
      else if (e.name == "TransitionIn" && p.inStart < 0) p.inStart = st;
      else if (e.name == "ScreenSwitch" || e.name == "ScreenSwitchThenClear") { if (p.switchAt < 0) p.switchAt = st; }
      else if (e.name == "TransitionNotifyFinished") p.finishAt = st;
      else if (e.name == "HideUntil") { pendingHide = 1; pendingStart = st; const int sq = refArg(e, 0, TArg::Seq); pendingUntil = sq >= 0 && size_t(sq) < n ? std::max(0.0, done[size_t(sq)]) : st; }
      else if (isSwipeLike(e.name)) {
        const bool plain = e.name == "Swipe"; const size_t o = plain ? 0 : 1;
        const int region = refArg(e, o + 3, TArg::Region);
        if (region < 0 || size_t(region) >= d.regions.size()) continue;
        TransitionPlan::Move m{region, st, st, numArg(e, o + 2), int(numArg(e, o)), int(numArg(e, o + 1)), strArg(e, o + 4), !plain};
        if (!plain) { const int sq = refArg(e, 0, TArg::Seq); const double until = sq >= 0 && size_t(sq) < n ? std::max(0.0, done[size_t(sq)]) : st; m.start = std::max(st, until); m.hiddenUntil = until; m.hold = true; }
        if (pendingHide > 0) { m.start = std::max(m.start, pendingUntil); m.hiddenUntil = std::max(m.hiddenUntil, pendingUntil); m.hold = true; pendingHide = -1; (void)pendingStart; }
        p.moves.push_back(m);
      }
    }
  }
  if (p.finishAt < 0) p.finishAt = p.end;
  return p;
}
std::vector<Cover> coversAt(const TransitionDef& d, const TransitionPlan& p, double t) {
  std::vector<Cover> out;
  for (size_t r = 0; r < d.regions.size(); r++) {
    // latest move of this region that has begun: either still hidden (holding) or swiping or finished
    const TransitionPlan::Move* cur = nullptr; const TransitionPlan::Move* first = nullptr;
    for (auto& m : p.moves) if (m.region == int(r)) { if (!first) first = &m; if (m.hiddenUntil <= t || m.hold || m.start <= t) if (std::min(m.start, m.hiddenUntil) <= t) cur = &m; }
    double cover;   // covered fraction 0..1 and which side it is anchored on
    bool fromOrigin;
    if (!cur) { if (!first || first->mode != 1) continue; cover = 1; fromOrigin = false; }   // a first Reveal means the region starts hidden
    else {
      const double prog = cur->secs > 0 ? std::clamp((t - cur->start) / cur->secs, 0.0, 1.0) : (t >= cur->start ? 1.0 : 0.0);
      if (cur->mode == 0) { cover = t < cur->start ? 0.0 : prog; fromOrigin = true; }        // Hide: grows from the origin side
      else { cover = t < cur->start ? 1.0 : 1.0 - prog; fromOrigin = false; }                // Reveal: uncovers from the origin side
    }
    if (cover <= 0) continue;
    const TRegion& g = d.regions[r]; const int dir = cur ? cur->dir : first->dir; Cover c{g.x, g.y, g.w, g.h, cur ? cur->colour : first->colour};
    const bool horiz = dir == 0 || dir == 1; const bool originFirst = dir == 0 || dir == 2;   // origin at left / top
    const double len = (horiz ? g.w : g.h) * cover; const bool atStart = fromOrigin ? originFirst : !originFirst;
    if (horiz) { c.w = len; if (!atStart) c.x = g.x + g.w - len; } else { c.h = len; if (!atStart) c.y = g.y + g.h - len; }
    out.push_back(c);
  }
  return out;
}
}
