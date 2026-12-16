// Opt-in regression check against the user's own disc/ISO ("golden" signatures). Renders and parses a fixed set of UI assets in RAM and compares a
// 64-bit hash (plus a 4x4 mean-colour grid for images, as a drift hint) with the lines of a golden file. Only hashes are stored: no pixels, text,
// charts or other disc content are written anywhere. Hashes are exact: they assume the same build flags/CPU float behaviour; refresh with --update.
// usage: karaoke-golden --source <iso|/dev/srN> --file <golden file> [--update]
#include "media/game_font.hpp"
#include "media/song_media.hpp"
#include "media/sprites.hpp"
#include "media/strings.hpp"
#include "media/swf_movie.hpp"
#include "media/tx2.hpp"
#include "script/engine.hpp"
#include "script/transition_player.hpp"
#ifdef KC_GOLDEN_SCREEN
#include "app/mode_screen.hpp"
#include "app/song_list_screen.hpp"
#include "app/choice_screen.hpp"
#include "app/results_screen.hpp"
#include "app/mic_assign_screen.hpp"
#include <SDL3/SDL.h>
#endif
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
using namespace kc;
namespace {
struct Item { uint64_t hash = 0; std::vector<int> grid; };
std::map<std::string, Item> items;
uint64_t fnv(const void* p, size_t n, uint64_t h = 1469598103934665603ull) { const auto* b = static_cast<const uint8_t*>(p); for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 1099511628211ull; } return h; }
uint64_t fnv(const std::string& s, uint64_t h = 1469598103934665603ull) { return fnv(s.data(), s.size(), h); }
void addText(const std::string& name, const std::string& text) { items[name].hash = fnv(text); }
void addImage(const std::string& name, const std::vector<uint8_t>& rgba, int w, int h) {
  Item it; it.hash = fnv(rgba.data(), rgba.size(), fnv(&w, sizeof w, fnv(&h, sizeof h)));
  for (int gy = 0; gy < 4; gy++) for (int gx = 0; gx < 4; gx++) {
    double s[3] = {0, 0, 0}; int n = 0;
    for (int y = gy * h / 4; y < (gy + 1) * h / 4; y++) for (int x = gx * w / 4; x < (gx + 1) * w / 4; x++, n++) { const uint8_t* p = &rgba[(size_t(y) * w + x) * 4]; for (int c = 0; c < 3; c++) s[c] += (p[c] * p[3] + 128 * (255 - p[3])) / 255.0; }
    for (int c = 0; c < 3; c++) it.grid.push_back(n ? int(s[c] / n) : 0);
  }
  items[name] = std::move(it);
}
bool swfFrame(const SongMedia& m, const std::string& entry, const char* label, int ticks, const std::string& name) {
  auto e = m.eeEntry("flash\\" + entry, "swf"); if (!e) { std::fprintf(stderr, "missing %s\n", entry.c_str()); return false; }
  auto mv = SwfMovie::load(*e); if (!mv) { std::fprintf(stderr, "load failed %s\n", entry.c_str()); return false; }
  mv->reset(); mv->tick(); if (label && !mv->gotoLabel(label, true)) { std::fprintf(stderr, "no label %s in %s\n", label, entry.c_str()); return false; }
  for (int i = 0; i < ticks; i++) mv->tick();
  const int w = mv->stageWidth() > 320 ? mv->stageWidth() / 2 : mv->stageWidth(), h = mv->stageWidth() > 320 ? mv->stageHeight() / 2 : mv->stageHeight();
  addImage(name, mv->render(w, h), w, h); return true;
}
}
int main(int argc, char** argv) {
  const char* src = nullptr; const char* file = nullptr; bool update = false;
  for (int i = 1; i < argc; i++) { std::string a = argv[i]; if (a == "--source" && i + 1 < argc) src = argv[++i]; else if (a == "--file" && i + 1 < argc) file = argv[++i]; else if (a == "--update") update = true; }
  if (!src || !file) { std::fputs("usage: karaoke-golden --source <iso|/dev/srN> --file <golden> [--update]\n", stderr); return 2; }
  auto m = SongMedia::open(src, "22376"); if (!m) { std::fprintf(stderr, "media open failed (%d)\n", int(m.error())); return 1; }
  bool ok = true;
  // movies
  for (int i = 1; i <= 9; i++) ok &= swfFrame(**m, "rank_icon_" + std::to_string(i), nullptr, 24, "swf/rank_icon_" + std::to_string(i));
  for (int i = 1; i <= 7; i++) { char b[32]; std::snprintf(b, sizeof b, "ptm_%02d_icon", i); ok &= swfFrame(**m, b, "Activated", 30, std::string("swf/") + b + "/Activated"); }
  for (const char* n : {"standardbutton", "widebutton", "widebutton_blue", "widebutton_red", "dualbutton_blue", "dualbutton_red", "dualbig", "dualmini", "pausemenubutton", "main_panel"})
    for (const char* l : {"Activated", "Deactivated"}) ok &= swfFrame(**m, n, l, 30, std::string("swf/") + n + "/" + l);
  for (const char* n : {"highscore_background", "ptm_battle", "ss_intro", "ss_instructions", "ss_bluewins_foreground"}) ok &= swfFrame(**m, n, nullptr, 40, std::string("swf/") + n);
  // textures
  for (const char* n : {"icons", "icons_brackets", "newmenu01", "newmenu02", "hearts", "menu_04"}) {
    auto e = (*m)->eeEntry(std::string("textures\\menuitem\\") + n, "tx2"); auto t = e ? parseTx2(*e) : std::unexpected(Err::Open);
    if (!t) { std::fprintf(stderr, "tx2 %s failed\n", n); ok = false; continue; }
    addImage(std::string("tx2/") + n, t->rgba(), int(t->width), int(t->height));
  }
  // sprite-sheet animation frames (64 wide: own pixel order) and a 64-wide particle sheet
  for (const char* n : {"anims\\star4", "anims\\star8", "anims\\bars3", "anims\\dance3", "particles\\sing_flash"}) {
    auto e = (*m)->eeEntry(std::string("textures\\") + n, "tx2"); auto t = e ? parseTx2(*e) : std::unexpected(Err::Open);
    if (!t) { std::fprintf(stderr, "tx2 %s failed\n", n); ok = false; continue; }
    std::string nm = n; for (auto& c : nm) if (c == '\\') c = '/';
    addImage("tx2/" + nm, t->rgba(), int(t->width), int(t->height));
  }
  // fonts: a line of Polish text composed from the atlas
  for (const char* fn : {"helv_bold_36pt_ordered", "helv_bold_21pt_ordered", "helv_reg_16pt_ordered"}) {
    auto fe = (*m)->eeEntry(std::string("font\\") + fn, "fnt"), te = (*m)->eeEntry(std::string("font\\") + fn, "tx2"); auto g = fe && te ? GameFont::load(*fe, *te) : std::unexpected(Err::Open);
    if (!g) { std::fprintf(stderr, "font %s failed\n", fn); ok = false; continue; }
    const std::string text = "Zażółć gęślą jaźń 0123456789"; const int w = std::max(1, int(g->textWidth(text)) + 4), h = g->lineHeight() + 4;
    std::vector<uint8_t> rgba(size_t(w) * h * 4, 0); const auto atlas = g->alphaPlane(); const int aw = g->atlasWidth();
    for (auto& p : g->layout(text)) for (int y = 0; y < p.h; y++) for (int x = 0; x < p.w; x++) { const int dx = int(p.dx) + x, dy = y; if (dx < 0 || dx >= w || dy >= h) continue; uint8_t a = atlas[size_t(p.sy + y) * aw + size_t(p.sx + x)]; uint8_t* o = &rgba[(size_t(dy) * w + dx) * 4]; o[0] = o[1] = o[2] = 255; o[3] = std::max(o[3], a); }
    addImage(std::string("font/") + fn, rgba, w, h);
  }
  // strings, sprites, colours (hash of the parsed content)
  for (const char* l : {"polish", "english"}) {
    auto e = (*m)->eeEntry(std::string("strings\\common\\misc\\") + l, "txt"); auto t = e ? parseStrings(*e) : std::unexpected(Err::Open);
    if (!t) { ok = false; continue; } std::string all; for (auto& s : t->lines) all += s + "\n"; addText(std::string("strings/misc/") + l, all);
  }
  if (auto e = (*m)->eeEntry("textures\\textures", "xml")) { if (auto v = parseSprites(*e)) { std::ostringstream o; for (auto& s : *v) o << s.name << s.texture << s.u << s.v << s.w << s.h << s.ox << s.oy << ";"; addText("xml/sprites", o.str()); } else ok = false; }
  if (auto e = (*m)->eeEntry("menustyle\\colours", "xml")) { if (auto v = parseColours(*e)) { std::ostringstream o; for (auto& [k, c] : *v) o << k << c << ";"; addText("xml/colours", o.str()); } else ok = false; }
#ifdef KC_GOLDEN_SCREEN
  // The composed "choose mode" screen, drawn with SDL's software renderer into a surface (no window, dummy video driver), at fixed time steps.
  { SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    Engine en(**m); for (const char* sc : {"scripts\\startupscript", "scripts\\screenguides", "scripts\\registertransitions"}) if (!en.run(sc)) { std::fprintf(stderr, "%s\n", en.lastError.c_str()); ok = false; }
    if (!SDL_Init(SDL_INIT_VIDEO)) { std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError()); ok = false; }
    else {
      SDL_Surface* surf = SDL_CreateSurface(ModeScreen::kW, ModeScreen::kH, SDL_PIXELFORMAT_RGBA32); SDL_Renderer* ren = surf ? SDL_CreateSoftwareRenderer(surf) : nullptr;
      std::string err; auto scr = ren ? ModeScreen::create(**m, en, ren, "polish", &err) : nullptr;
      if (!scr) { std::fprintf(stderr, "screen: %s\n", ren ? err.c_str() : SDL_GetError()); ok = false; }
      else {
        auto shot = [&](const std::string& name) { scr->draw(); SDL_Surface* rd = SDL_RenderReadPixels(ren, nullptr); if (!rd) { ok = false; return; }
          SDL_Surface* cv = SDL_ConvertSurface(rd, SDL_PIXELFORMAT_RGBA32); SDL_DestroySurface(rd); if (!cv) { ok = false; return; }
          std::vector<uint8_t> px(size_t(cv->w) * cv->h * 4); for (int y = 0; y < cv->h; y++) std::copy_n(static_cast<uint8_t*>(cv->pixels) + size_t(y) * cv->pitch, size_t(cv->w) * 4, px.data() + size_t(y) * cv->w * 4);
          addImage(name, px, cv->w, cv->h); SDL_DestroySurface(cv); };
        shot("screen/gamemode/t0");
        { auto songs = SongListScreen::create(**m, en, ren, "polish", &err);
          if (!songs) { std::fprintf(stderr, "song list: %s\n", err.c_str()); ok = false; }
          else {
            std::string labels; for (int i = 0; i < songs->count(); i++) labels += std::to_string(songs->songId(i)) + songs->songLabel(i) + ";"; addText("songs/carousel_order", labels);
            auto shotS = [&](const std::string& name) { songs->draw(); SDL_Surface* rd = SDL_RenderReadPixels(ren, nullptr); if (!rd) { ok = false; return; }
              SDL_Surface* cv = SDL_ConvertSurface(rd, SDL_PIXELFORMAT_RGBA32); SDL_DestroySurface(rd); if (!cv) { ok = false; return; }
              std::vector<uint8_t> px(size_t(cv->w) * cv->h * 4); for (int y = 0; y < cv->h; y++) std::copy_n(static_cast<uint8_t*>(cv->pixels) + size_t(y) * cv->pitch, size_t(cv->w) * 4, px.data() + size_t(y) * cv->w * 4);
              addImage(name, px, cv->w, cv->h); SDL_DestroySurface(cv); };
            for (int i : {0, 4, songs->count() - 1}) { songs->select(i); for (int k = 0; k < 150; k++) songs->advance(0.02); shotS("screen/songlist/select" + std::to_string(i)); }
          } }
        { struct C { const char* n; const char* t; std::vector<std::string> o; } cs[] = {{"players", "SING_PLAYER_SETUP", {"SING_ONE_PLAYER", "SING_TWO_PLAYER"}}, {"difficulty", "SING_DIFFICULTY", {"SING_EASY", "SING_MEDIUM", "SING_HARD"}}};
          for (auto& c : cs) { auto ch = ChoiceScreen::create(**m, en, ren, "polish", c.t, c.o, &err); if (!ch) { std::fprintf(stderr, "choice: %s\n", err.c_str()); ok = false; continue; }
            for (int i = 0; i < ch->count(); i++) { ch->select(i); ch->draw(); SDL_Surface* rd = SDL_RenderReadPixels(ren, nullptr); if (!rd) { ok = false; continue; }
              SDL_Surface* cv = SDL_ConvertSurface(rd, SDL_PIXELFORMAT_RGBA32); SDL_DestroySurface(rd); if (!cv) { ok = false; continue; }
              std::vector<uint8_t> px(size_t(cv->w) * cv->h * 4); for (int y = 0; y < cv->h; y++) std::copy_n(static_cast<uint8_t*>(cv->pixels) + size_t(y) * cv->pitch, size_t(cv->w) * 4, px.data() + size_t(y) * cv->w * 4);
              addImage(std::string("screen/") + c.n + "/select" + std::to_string(i), px, cv->w, cv->h); SDL_DestroySurface(cv); } } }
        { auto ms = MicAssignScreen::create(**m, en, ren, "polish", 2, false, &err); if (!ms) { std::fprintf(stderr, "mics: %s\n", err.c_str()); ok = false; }
          else { struct L { const char* n; double a, b; bool swap; } ls[] = {{"both", -12, -20, false}, {"blue_only", -15, -62, false}, {"none", -62, -62, false}, {"swapped", -15, -62, true}};
            for (auto& l : ls) { if (l.swap) ms->swap(); ms->setLevelsForTest(l.a, l.b); ms->draw(); SDL_Surface* rd = SDL_RenderReadPixels(ren, nullptr); if (!rd) { ok = false; continue; }
              SDL_Surface* cv = SDL_ConvertSurface(rd, SDL_PIXELFORMAT_RGBA32); SDL_DestroySurface(rd); if (!cv) { ok = false; continue; }
              std::vector<uint8_t> px(size_t(cv->w) * cv->h * 4); for (int y = 0; y < cv->h; y++) std::copy_n(static_cast<uint8_t*>(cv->pixels) + size_t(y) * cv->pitch, size_t(cv->w) * 4, px.data() + size_t(y) * cv->w * 4);
              addImage(std::string("screen/mics/") + l.n, px, cv->w, cv->h); SDL_DestroySurface(cv); } } }
        { struct R { const char* n; int players; uint32_t s1, s2; } rs[] = {{"solo_6800", 1, 6800, 0}, {"duet_9700_3100", 2, 9700, 3100}, {"solo_300", 1, 300, 0}};
          for (auto& r : rs) { ResultsData rd; rd.players = r.players; rd.song = "Synthetic Artist - Synthetic Title"; const uint32_t sc[2] = {r.s1, r.s2};
            for (int i = 0; i < r.players; i++) { auto& P = rd.p[i]; P.score = sc[i]; P.maxPoints = 1000; P.golden = sc[i] / 10 * 3 / 10; P.notes = sc[i] / 10 - P.golden; }
            auto sr = ResultsScreen::create(**m, ren, "polish", rd, &err); if (!sr) { std::fprintf(stderr, "results: %s\n", err.c_str()); ok = false; continue; }
            for (int k = 0; k < 250; k++) sr->advance(0.02);   // 5 s: counters done, rank movie settled, stars animating
            sr->draw(); SDL_Surface* rd2 = SDL_RenderReadPixels(ren, nullptr); if (!rd2) { ok = false; continue; }
            SDL_Surface* cv = SDL_ConvertSurface(rd2, SDL_PIXELFORMAT_RGBA32); SDL_DestroySurface(rd2); if (!cv) { ok = false; continue; }
            std::vector<uint8_t> px(size_t(cv->w) * cv->h * 4); for (int y = 0; y < cv->h; y++) std::copy_n(static_cast<uint8_t*>(cv->pixels) + size_t(y) * cv->pitch, size_t(cv->w) * 4, px.data() + size_t(y) * cv->w * 4);
            addImage(std::string("screen/results/") + r.n, px, cv->w, cv->h); SDL_DestroySurface(cv); } }
        for (int i = 0; i < ModeScreen::kModes; i++) { scr->select(i); for (int k = 0; k < 100; k++) scr->advance(0.02); shot(std::string("screen/gamemode/select") + std::to_string(i) + "_" + scr->modeName(i)); }
      }
      scr.reset(); if (ren) SDL_DestroyRenderer(ren); if (surf) SDL_DestroySurface(surf); SDL_Quit();
    } }
#endif
  // engine data: what the scripts register
  { Engine en(**m); for (const char* sc : {"scripts\\startupscript", "scripts\\screenguides", "scripts\\flashmenu", "scripts\\registertransitions"}) if (!en.run(sc)) { std::fprintf(stderr, "%s\n", en.lastError.c_str()); ok = false; }
    std::ostringstream g; g << en.language << "|"; for (auto& [k, v] : en.guides) { g << k << ":"; for (double d : v) g << d << ","; g << ";"; } addText("engine/guides", g.str());
    std::ostringstream mv; for (auto& [k, v] : en.movies) mv << k << "=" << v << ";"; addText("engine/movies", mv.str());
    std::ostringstream tr; for (auto& t : en.transitions) { tr << t.from << ">" << t.to << "{"; for (auto& r : t.regions) tr << r.name << r.x << "," << r.y << "," << r.w << "," << r.h << ";"; for (auto& sq : t.sequences) { tr << "["; for (int e : sq) { tr << t.events[size_t(e)].name << "("; for (auto& a : t.events[size_t(e)].args) tr << int(a.kind) << ":" << a.num << a.str << ","; tr << ")"; } tr << "]"; } tr << "}"; }
    addText("engine/transitions", tr.str());
    if (auto* t = en.findTransition("Splash", "GameMode")) { auto p = planTransition(*t, 0.4, 0.5); char b[160]; std::snprintf(b, sizeof b, "%.6f %.6f %.6f %.6f %.6f", p.switchAt, p.outStart, p.inStart, p.finishAt, p.end); addText("engine/plan_splash_gamemode", b); } else ok = false; }
  if (!ok) { std::fputs("some assets could not be produced; not comparing\n", stderr); return 1; }
  if (update) {
    std::ofstream o(file); for (auto& [k, it] : items) { char h[32]; std::snprintf(h, sizeof h, "%016llx", (unsigned long long)it.hash); o << k << " " << h; for (int v : it.grid) o << " " << v; o << "\n"; }
    std::printf("wrote %zu signatures to %s\n", items.size(), file); return 0;
  }
  std::map<std::string, std::pair<uint64_t, std::vector<int>>> want; { std::ifstream in(file); std::string line; while (std::getline(in, line)) { std::istringstream s(line); std::string k, h; s >> k >> h; if (k.empty()) continue; std::vector<int> g; int v; while (s >> v) g.push_back(v); want[k] = {std::stoull(h, nullptr, 16), g}; } }
  if (want.empty()) { std::fprintf(stderr, "golden file %s missing or empty (create it with --update)\n", file); return 1; }
  int bad = 0;
  for (auto& [k, it] : items) {
    auto w = want.find(k); if (w == want.end()) { std::printf("NEW   %s (not in golden file)\n", k.c_str()); bad++; continue; }
    if (w->second.first == it.hash) continue;
    int d = 0; for (size_t i = 0; i < it.grid.size() && i < w->second.second.size(); i++) d = std::max(d, std::abs(it.grid[i] - w->second.second[i]));
    std::printf("DIFF  %s%s\n", k.c_str(), it.grid.empty() ? "" : (d <= 2 ? " (mean colours within 2: small rendering drift)" : " (mean colours differ: visible change)")); bad++;
  }
  for (auto& [k, v] : want) if (!items.count(k)) { std::printf("GONE  %s (in golden file, no longer produced)\n", k.c_str()); bad++; }
  std::printf("%zu signatures checked, %d problems\n", items.size(), bad);
  return bad ? 1 : 0;
}
