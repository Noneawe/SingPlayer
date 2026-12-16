#pragma once
#include "media/song_media.hpp"
#include "script/lua_vm.hpp"
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>
namespace kc {
// Host side of the game's Lua scripts: real implementations of the engine calls understood so far, stubs (logged) for the rest.
// Implemented: Script.{DisplayMessage,LoadScript,CacheScript,AddFunctionToRegistry}, Menus.{CreateGuidePoint,CreateGuideBox,CreateGuideLength,
// SetLanguage,AddLanguage,SetMomentumRate,CacheScript}, FlashManager.{RegisterFlashMovie,LoadFlashMovie}, Transition.create() builders (any method other than CreateRegion/CreateSequence/AddEvent
// is recorded as an event), TransitionManager.RegisterTransition; the constants Hide/Reveal/LeftToRight/... come from the scripts themselves.
// Scripts are read from the source on demand and never stored; the collected data (guides, movie paths, screen graph) lives in RAM only.
// Declarative transition built by scripts through Transition.create(): regions (named screen rectangles), sequences (ordered event lists)
// and events (name + arguments). Arguments are numbers, strings or references to a region, a sequence or another event. Data only: how
// the original engine executes events is not known, see TransitionPlayer assumptions in docs/COMPATIBILITY.md.
struct TArg { enum Kind { Num, Str, Region, Seq, Event } kind = Num; double num = 0; std::string str; };
struct TEvent { std::string name; std::vector<TArg> args; };
struct TRegion { std::string name; double x = 0, y = 0, w = 0, h = 0; };
struct TransitionDef {
  std::string from, to;
  std::vector<TRegion> regions; std::vector<TEvent> events; std::vector<std::vector<int>> sequences;   // sequences[i] = indices into events
};
class Engine {
public:
  explicit Engine(const SongMedia& media);
  bool run(const std::string& entry);                          // e.g. "scripts\\startupscript"; false = error in lastError
  lua::Vm vm;
  std::string lastError, language;
  double momentumRate = 0;                                    // Menus.SetMomentumRate (scroll smoothing speed; 0 = not set)
  std::map<std::string, std::vector<double>> guides;          // Menus.CreateGuide*: name -> numbers (point: x y, box: x y w h, length: v)
  std::map<std::string, std::string> movies;                   // FlashManager.RegisterFlashMovie/LoadFlashMovie: logical name -> "Flash/x.swf"
  std::vector<TransitionDef> transitions;                      // TransitionManager.RegisterTransition: the registered definitions
  const TransitionDef* findTransition(const std::string& from, const std::string& to) const;
  std::vector<std::string> cached, languages;
  std::map<std::string, int> unknownCalls;                     // stubbed engine calls: dotted path -> count
  lua::Vm::StubLog trace;                                      // optional: called for every stubbed call with its arguments
  std::optional<std::pair<double, double>> point(const std::string& name) const;
  std::optional<double> length(const std::string& name) const;
  std::optional<std::vector<double>> box(const std::string& name) const;
private:
  lua::Value newTransition();
  std::vector<TransitionDef> building_;
  struct Reg { size_t id; std::string from, to; }; std::vector<Reg> registered_;   // scripts register a builder before filling it: copied when the outermost run() ends
  lua::Value api(const std::string& name, std::map<std::string, lua::NativeFn> fns);
  const SongMedia& media_;
  int depth_ = 0;
};
}
