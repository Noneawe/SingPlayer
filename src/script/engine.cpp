#include "script/engine.hpp"
#include <cctype>
namespace kc {
using lua::NativeFn; using lua::Value; using lua::Vm;
namespace {
std::string entryFor(std::string p) {   // "FileSystem/Scripts/Sub/Name.lua" -> "scripts\sub\name"
  const std::string pre = "FileSystem/Scripts/"; if (p.rfind(pre, 0) == 0) p = p.substr(pre.size());
  if (p.size() > 4 && p.substr(p.size() - 4) == ".lua") p.resize(p.size() - 4);
  for (auto& c : p) c = c == '/' ? '\\' : char(std::tolower((unsigned char)c));
  return "scripts\\" + p;
}
std::vector<std::string> strs(const std::vector<Value>& a) { std::vector<std::string> o; for (auto& v : a) if (v.type() == Value::T::String) o.push_back(v.str()); return o; }
std::vector<double> nums(const std::vector<Value>& a) { std::vector<double> o; for (auto& v : a) if (v.type() == Value::T::Number) o.push_back(v.num()); return o; }
}
Value Engine::api(const std::string& name, std::map<std::string, NativeFn> fns) {
  auto t = std::make_shared<lua::Table>();
  for (auto& [k, f] : fns) t->set(Value::string(k), Vm::native(name + "." + k, f));
  t->missing = [this, name](Vm&, const Value& k) { return Vm::stub(name + "." + Vm::toString(k), [this](const std::string& p, const std::vector<Value>& a) { unknownCalls[p]++; if (trace) trace(p, a); }); };
  return Value::table(t);
}
Engine::Engine(const SongMedia& media) : media_(media) {
  vm.globals()->missing = [this](Vm&, const Value& k) { return Vm::stub(Vm::toString(k), [this](const std::string& p, const std::vector<Value>& a) { unknownCalls[p]++; if (trace) trace(p, a); }); };
  auto none = [](Vm&, std::vector<Value>&) { return std::vector<Value>{}; };
  auto guide = [this](Vm&, std::vector<Value>& a) { auto s = strs(a); if (!s.empty()) guides[s[0]] = nums(a); return std::vector<Value>{}; };
  vm.setGlobal("Script", api("Script", {
    {"DisplayMessage", none},
    {"LoadScript", [this](Vm&, std::vector<Value>& a) { auto s = strs(a); if (!s.empty()) run(entryFor(s[0])); return std::vector<Value>{}; }},
    {"CacheScript", [this](Vm&, std::vector<Value>& a) { auto s = strs(a); if (!s.empty()) cached.push_back(s[0]); return std::vector<Value>{}; }},
    {"AddFunctionToRegistry", none}}));
  vm.setGlobal("Menus", api("Menus", {
    {"CreateGuidePoint", guide}, {"CreateGuideBox", guide}, {"CreateGuideLength", guide},
    {"SetLanguage", [this](Vm&, std::vector<Value>& a) { auto s = strs(a); if (!s.empty()) language = s[0]; return std::vector<Value>{}; }},
    {"SetMomentumRate", [this](Vm&, std::vector<Value>& a) { auto n = nums(a); if (!n.empty()) momentumRate = n[0]; return std::vector<Value>{}; }},
    {"AddLanguage", [this](Vm&, std::vector<Value>& a) { auto s = strs(a); if (!s.empty()) languages.push_back(s[0]); return std::vector<Value>{}; }},
    {"CacheScript", [this](Vm&, std::vector<Value>& a) { auto s = strs(a); if (!s.empty()) cached.push_back(s[0]); return std::vector<Value>{}; }}}));
  auto movie = [this](Vm&, std::vector<Value>& a) { auto s = strs(a); if (s.size() >= 2) movies[s[0]] = s[1]; return std::vector<Value>{}; };
  vm.setGlobal("FlashManager", api("FlashManager", {{"RegisterFlashMovie", movie}, {"LoadFlashMovie", movie}}));
  vm.setGlobal("TransitionManager", api("TransitionManager", {{"RegisterTransition", [this](Vm&, std::vector<Value>& a) {
    auto s = strs(a); if (s.size() < 2 || a.empty() || a[0].type() != Value::T::Number) return std::vector<Value>{};
    const size_t id = size_t(a[0].num()); if (id >= building_.size() || registered_.size() >= 2000) return std::vector<Value>{};
    registered_.push_back({id, s[s.size() - 2], s[s.size() - 1]}); return std::vector<Value>{}; }}}));
  vm.setGlobal("Transition", api("Transition", {{"create", [this](Vm&, std::vector<Value>&) { return std::vector<Value>{newTransition()}; }}}));
}
const TransitionDef* Engine::findTransition(const std::string& from, const std::string& to) const {
  for (auto& t : transitions) if (t.from == from && t.to == to) return &t;
  return nullptr;
}
Value Engine::newTransition() {
  if (building_.size() >= 4000) throw Vm::LuaError{"too many Transition.create() calls"};
  const size_t id = building_.size(); building_.emplace_back();
  auto T = std::make_shared<lua::Table>(); T->set(Value::string("ptr"), Value::number(double(id)));
  const lua::Table* self = T.get();   // raw pointer on purpose: capturing T in functions stored inside T would be a reference cycle
  auto drop = [self](std::vector<Value>& a) { if (!a.empty() && a[0].type() == Value::T::Table && a[0].tbl() == self) a.erase(a.begin()); };   // colon-call self
  auto tagged = [](const char* k, size_t i) { auto t = Vm::newTable(); t.tbl()->set(Value::string(k), Value::number(double(i))); return t; };
  T->set(Value::string("CreateRegion"), Vm::native("CreateRegion", [this, id, drop, tagged](Vm&, std::vector<Value>& a) {
    drop(a); TRegion r; if (!a.empty() && a[0].type() == Value::T::String) r.name = a[0].str();
    std::vector<double> n = nums(a); if (n.size() >= 4) { r.x = n[0]; r.y = n[1]; r.w = n[2]; r.h = n[3]; }
    auto& d = building_[id]; if (d.regions.size() >= 256) throw Vm::LuaError{"too many regions"}; d.regions.push_back(r); return std::vector<Value>{tagged("region", d.regions.size() - 1)}; }));
  T->set(Value::string("CreateSequence"), Vm::native("CreateSequence", [this, id, tagged](Vm&, std::vector<Value>&) {
    auto& d = building_[id]; if (d.sequences.size() >= 256) throw Vm::LuaError{"too many sequences"}; d.sequences.emplace_back(); return std::vector<Value>{tagged("seq", d.sequences.size() - 1)}; }));
  T->set(Value::string("AddEvent"), Vm::native("AddEvent", [this, id, drop](Vm&, std::vector<Value>& a) {
    drop(a); auto& d = building_[id];
    if (a.size() < 2 || a[0].type() != Value::T::Table || a[1].type() != Value::T::Table) throw Vm::LuaError{"AddEvent expects a sequence and an event"};
    const Value sq = a[0].tbl()->get(Value::string("seq")), ev = a[1].tbl()->get(Value::string("event"));
    if (sq.type() != Value::T::Number || ev.type() != Value::T::Number || size_t(sq.num()) >= d.sequences.size() || size_t(ev.num()) >= d.events.size()) throw Vm::LuaError{"AddEvent: bad sequence or event"};
    d.sequences[size_t(sq.num())].push_back(int(ev.num())); return std::vector<Value>{}; }));
  T->missing = [this, id, drop](Vm&, const Value& k) {   // every other method makes an event
    const std::string name = Vm::toString(k);
    return Vm::native(name, [this, id, name, drop](Vm&, std::vector<Value>& a) {
      drop(a); auto& d = building_[id]; if (d.events.size() >= 100000) throw Vm::LuaError{"too many events"};
      TEvent e; e.name = name;
      for (auto& v : a) { TArg g;
        if (v.type() == Value::T::Number) { g.kind = TArg::Num; g.num = v.num(); }
        else if (v.type() == Value::T::String) { g.kind = TArg::Str; g.str = v.str(); }
        else if (v.type() == Value::T::Table) { static const std::pair<const char*, TArg::Kind> ks[] = {{"region", TArg::Region}, {"seq", TArg::Seq}, {"event", TArg::Event}}; bool ok = false;
          for (auto& [key, kind] : ks) { Value r = v.tbl()->get(Value::string(key)); if (r.type() == Value::T::Number) { g.kind = kind; g.num = r.num(); ok = true; break; } }
          if (!ok) continue; }
        else continue;
        e.args.push_back(g); }
      d.events.push_back(std::move(e)); auto t = Vm::newTable(); t.tbl()->set(Value::string("event"), Value::number(double(d.events.size() - 1))); return std::vector<Value>{t}; });
  };
  return Value::table(T);
}
bool Engine::run(const std::string& entry) {
  if (depth_ >= 8) { lastError = "script nesting too deep at " + entry; return false; }
  auto e = media_.eeEntry(entry, "lua"); if (!e) { lastError = "script not found: " + entry; return false; }
  auto c = parseLua50(*e); if (!c) { lastError = "not Lua 5.0 bytecode: " + entry; return false; }
  depth_++;
  auto r = vm.call(vm.load(std::make_shared<LuaChunk>(std::move(*c)), entry));
  depth_--;
  if (depth_ == 0) { transitions.clear(); for (auto& g : registered_) { TransitionDef d = building_[g.id]; d.from = g.from; d.to = g.to; transitions.push_back(std::move(d)); } }
  if (!r) { lastError = r.error(); return false; }
  return true;
}
std::optional<std::pair<double, double>> Engine::point(const std::string& n) const { auto it = guides.find(n); if (it == guides.end() || it->second.size() < 2) return std::nullopt; return std::make_pair(it->second[0], it->second[1]); }
std::optional<double> Engine::length(const std::string& n) const { auto it = guides.find(n); if (it == guides.end() || it->second.empty()) return std::nullopt; return it->second[0]; }
std::optional<std::vector<double>> Engine::box(const std::string& n) const { auto it = guides.find(n); if (it == guides.end() || it->second.size() < 4) return std::nullopt; return it->second; }
}
