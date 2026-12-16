#include "app/mode_screen.hpp"
#include "app/gfont.hpp"
#include "app/sheets.hpp"
#include "media/sprites.hpp"
#include "media/strings.hpp"
#include "media/swf_movie.hpp"
#include "media/tx2.hpp"
#include "script/transition_player.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <map>
#include <optional>
namespace kc {
namespace {
struct Mode { const char* name; const char* desc; const char* guide; const char* sprite; };
const Mode kModesTable[ModeScreen::kModes] = {{"SING_SING", "SING_PICK_SONG", "GameMode_SingIconOffset", "menu_HeartIcon"}, {"SING_PTM", "SING_PTM_DESC", "GameMode_PTMIconOffset", "menu_PlusIcon"},
  {"SING_CAREER_MODE", "SING_CAREER_DESC", "GameMode_CareerIconOffset", "menu_StarIcon"}, {"SING_KARAOKE", "SING_PICK_KARAOKE", "GameMode_FreeStyleIconOffset", "menu_DisqueIcon"},
  {"SING_GAME_OPTIONS", "SING_GAME_OPTIONS_DESC", "GameMode_OptionsIconOffset", "menu_SpannerIcon"}, {"SING_GAME_SETUP", "SING_GAME_SETUP", "GameMode_ChartsIconOffset", "menu_SegmentIcon"}};
}
struct ModeScreen::Impl {
  SDL_Renderer* ren = nullptr; const SongMedia* media = nullptr;
  std::optional<StringTable> tab; std::optional<StringIds> ids; std::map<std::string, uint32_t> col; std::map<std::string, Sprite> spr;
  GFont fTitle, fItem, fSmall; std::unique_ptr<Sheets> sheets; std::optional<SwfMovie> bar; SDL_Texture* barTex = nullptr;
  std::pair<double, double> titlePos, namePos, descPos, menuPos, barSize, heartSel, iconOff[kModes];
  TransitionPlan plan; int sel = 0; double clock = 0, acc = 0; bool barDirty = true, barSettled = false, barStarted = false;
  ~Impl() { if (barTex) SDL_DestroyTexture(barTex); }
  std::string str(const char* n) const { const std::string* s = tab->byId(*ids, n); return s ? *s : std::string(n); }
  uint32_t colour(const char* n, uint32_t def) const { auto it = col.find(n); return it == col.end() ? def : it->second; }
  void sprite(const char* name, float x, float y, std::array<Uint8, 3> c) {
    auto it = spr.find(name); if (it == spr.end()) return; const Tex* t = sheets->get(it->second.texture); if (!t) return;
    SDL_FRect s{float(it->second.u), float(it->second.v), float(it->second.w), float(it->second.h)}, d{x + it->second.ox, y + it->second.oy, s.w, s.h};
    SDL_SetTextureColorMod(t->t, c[0], c[1], c[2]); SDL_RenderTexture(ren, t->t, &s, &d);
  }
};
ModeScreen::ModeScreen(std::unique_ptr<Impl> i) : p_(std::move(i)) {}
ModeScreen::~ModeScreen() = default;
std::unique_ptr<ModeScreen> ModeScreen::create(const SongMedia& m, const Engine& en, SDL_Renderer* ren, const std::string& lang, std::string* error) {
  auto fail = [&](const std::string& e) -> std::unique_ptr<ModeScreen> { if (error) *error = e; return nullptr; };
  auto im = std::make_unique<Impl>(); Impl& s = *im; s.ren = ren; s.media = &m;
  auto need = [&](const char* g, std::pair<double, double>& out) { auto p = en.point(g); if (!p) return false; out = *p; return true; };
  const char* names[] = {"Common_MenuTitlePos", "Common_MenuOptionNamePos", "Common_MenuOptionDescPos", "GameMode_ModeMenuPos", "GameMode_MenuBarSize", "GameMode_HeartSelectorOffset"};
  std::pair<double, double>* outs[] = {&s.titlePos, &s.namePos, &s.descPos, &s.menuPos, &s.barSize, &s.heartSel};
  for (int i = 0; i < 6; i++) if (!need(names[i], *outs[i])) return fail(std::string("guide missing: ") + names[i]);
  for (int i = 0; i < kModes; i++) if (!need(kModesTable[i].guide, s.iconOff[i])) return fail(std::string("guide missing: ") + kModesTable[i].guide);
  for (const std::string& l : {lang, std::string("english")}) {
    auto te = m.eeEntry("strings\\common\\misc\\" + l, "txt"), ie = m.eeEntry("strings\\common\\misc\\ids", "txt"); if (!te || !ie) continue;
    auto t = parseStrings(*te); auto d = parseStringIds(*ie); if (t && d) { s.tab = std::move(*t); s.ids = std::move(*d); break; }
  }
  if (!s.tab) return fail("string tables not available");
  if (auto e = m.eeEntry("menustyle\\colours", "xml")) if (auto c = parseColours(*e)) s.col = std::move(*c);
  if (auto e = m.eeEntry("textures\\textures", "xml")) if (auto v = parseSprites(*e)) for (auto& sp : *v) s.spr[sp.name] = sp;
  if (!s.fTitle.load(ren, m, "helv_bold_36pt_ordered") || !s.fItem.load(ren, m, "helv_bold_21pt_ordered") || !s.fSmall.load(ren, m, "helv_reg_16pt_ordered")) return fail("game fonts not available");
  s.sheets = std::make_unique<Sheets>(Sheets{ren, m, {}});
  auto e = m.eeEntry("flash\\main_panel", "swf"); if (!e) return fail("panel movie missing");
  auto mv = SwfMovie::load(*e); if (!mv) return fail("panel movie failed to load");
  s.bar = std::move(*mv);
  const int bw = int(s.barSize.first), bh = int(s.barSize.second);
  s.barTex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, bw * 2, bh * 2); if (!s.barTex) return fail("texture creation failed");
  SDL_SetTextureBlendMode(s.barTex, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(s.barTex, SDL_SCALEMODE_LINEAR);
  // Entry follows the game's Splash -> GameMode transition; there is no splash screen here, so "out" lasts 0, "in" lasts the panel movie's label span.
  const TransitionDef* enter = en.findTransition("Splash", "GameMode"); if (!enter) return fail("transition Splash -> GameMode not registered");
  s.plan = planTransition(*enter, 0.0, s.bar->labelSeconds("TransitionInSelected"));
  s.bar->reset(); s.bar->tick(); s.bar->gotoLabel("Blank", false);
  return std::unique_ptr<ModeScreen>(new ModeScreen(std::move(im)));
}
void ModeScreen::advance(double dt) {
  Impl& s = *p_; s.clock += dt; s.acc += dt; const double fps = s.bar->frameRate() > 0 ? s.bar->frameRate() : 50;
  if (!s.barStarted && s.clock >= s.plan.inStart) { s.bar->gotoLabel("TransitionInSelected", true); s.barStarted = true; s.barDirty = true; }
  while (s.acc >= 1.0 / fps) { s.acc -= 1.0 / fps; if (s.barStarted && s.bar->playing()) { s.bar->tick(); s.barDirty = true; } else if (s.barStarted && !s.barSettled) { s.bar->gotoLabel("Activated", true); s.barSettled = true; s.barDirty = true; } }
}
void ModeScreen::select(int i) { p_->sel = (i % kModes + kModes) % kModes; }
int ModeScreen::selected() const { return p_->sel; }
const char* ModeScreen::modeName(int i) const { return kModesTable[(i % kModes + kModes) % kModes].name; }
void ModeScreen::draw() {
  Impl& s = *p_; SDL_Renderer* ren = s.ren; const bool switched = s.clock >= s.plan.switchAt; const int sel = s.sel;
  const uint32_t bgc = s.colour("Background", 0xfff2f2f2u);
  SDL_SetRenderDrawColor(ren, Uint8(bgc & 255), Uint8(bgc >> 8 & 255), Uint8(bgc >> 16 & 255), 255); SDL_RenderClear(ren);
  if (switched) s.fTitle.draw(ren, s.str("SING_CHOOSE_MODE"), float(s.titlePos.first), float(s.titlePos.second) - s.fTitle.f->lineHeight(), 1.0f, 175, 175, 180);
  const int bw = int(s.barSize.first), bh = int(s.barSize.second); const float bx = float(s.menuPos.first) - bw, by = float(s.menuPos.second);   // right edge at ModeMenuPos.x
  if (s.barDirty) { auto px = s.bar->render(bw * 2, bh * 2, true); SDL_UpdateTexture(s.barTex, nullptr, px.data(), bw * 2 * 4); s.barDirty = false; }
  { const SDL_FRect r{bx, by, float(bw), float(bh)}; SDL_RenderTexture(ren, s.barTex, nullptr, &r); }
  if (switched) {
    s.fItem.draw(ren, s.str(kModesTable[sel].name), float(s.namePos.first), float(s.namePos.second), 1.0f, 30, 30, 30);
    s.fSmall.draw(ren, s.str(kModesTable[sel].desc), float(s.descPos.first), float(s.descPos.second), 1.0f, 30, 30, 30);
    const float cell = float(bw - 40) / kModes;
    for (int i = 0; i < kModes; i++) {
      const float cx = bx + 20 + cell * i + float(s.iconOff[i].first), cy = by + 70 + float(s.iconOff[i].second);
      s.sprite(kModesTable[i].sprite, cx, cy, i == sel ? std::array<Uint8, 3>{30, 30, 30} : std::array<Uint8, 3>{255, 255, 255});
      if (i == sel) s.sprite("menu_LargeHeartIcon", cx + float(s.heartSel.first), cy + float(s.heartSel.second), {30, 30, 30});
    }
  }
  const float sc = 0.8f, y = kH - 28; const std::string a = s.str("SING_LEGEND_NAVIGATE"), se = s.str("SING_LEGEND_SELECT"), q = s.str("SING_LEGEND_BACK");
  s.fSmall.draw(ren, a, 60, y, sc, 70, 70, 80); s.fSmall.draw(ren, se, (kW - s.fSmall.width(se, sc)) / 2, y, sc, 70, 70, 80); s.fSmall.draw(ren, q, kW - 60 - s.fSmall.width(q, sc), y, sc, 70, 70, 80);
}
}
