#pragma once
#include "script/engine.hpp"
#include <string>
#include <vector>
namespace kc {
// Schedule and visual state of a scripted transition (TransitionDef). ASSUMPTIONS, inferred from the 98 definitions on the disc but not
// verified against the original engine:
//  - sequences start together at t = 0; the events of one sequence run in order; an event that names another sequence waits until that
//    sequence has finished (references to its own sequence are ignored);
//  - TransitionOut / TransitionIn last as long as the host says (e.g. the label length of the screen's movies), Delay(t) and the swipe
//    events last their time argument, every other event is instantaneous;
//  - Swipe(mode, direction, seconds, region, colour): mode Hide = 0 / Reveal = 1, direction LeftToRight = 0 / RightToLeft = 1 / TopToBottom = 2 /
//    BottomToTop = 3 (constants defined by TransitionCommon.lua), a cover of the named colour grows over the region (Hide, starting at the
//    direction's origin side) or shrinks away (Reveal, uncovering from the origin side);
//  - HideThenSwipe(seq, mode, dir, secs, region, colour) and HoldThenSwipe/WaitThenSwipe: the region is covered until `seq` has finished, then swiped;
//    HideUntil(seq) covers the region of the next swipe event of its sequence until `seq` has finished;
//  - the cover state of a region is the one set by its latest-starting event.
struct TransitionPlan {
  double switchAt = -1, outStart = -1, inStart = -1, finishAt = -1, end = 0;   // seconds; -1 = event absent
  std::vector<std::pair<double, std::string>> sounds;                          // time, sound name
  struct Move { int region; double start, hiddenUntil, secs; int mode, dir; std::string colour; bool hold; };
  std::vector<Move> moves;                                                      // cover changes, in script order
};
struct Cover { double x, y, w, h; std::string colour; };
TransitionPlan planTransition(const TransitionDef& d, double outSeconds, double inSeconds);
std::vector<Cover> coversAt(const TransitionDef& d, const TransitionPlan& p, double t);
}
