#include "app/choice_screen.hpp"
#include "app/gfont.hpp"
#include "media/sprites.hpp"
#include "media/strings.hpp"
#include <map>
#include <optional>
namespace kc {
struct ChoiceScreen::Impl {
  SDL_Renderer* ren = nullptr; std::optional<StringTable> tab; std::optional<StringIds> ids; std::map<std::string, uint32_t> col;
  GFont fTitle, fItem, fSmall; std::pair<double, double> titlePos{35, 181}, namePos{55, 228}; std::string title; std::vector<std::string> opts; int sel = 0;
  std::string str(const std::string& n) const { const std::string* s = tab->byId(*ids, n); return s ? *s : n; }
};
ChoiceScreen::ChoiceScreen(std::unique_ptr<Impl> i) : p_(std::move(i)) {}
ChoiceScreen::~ChoiceScreen() = default;
std::unique_ptr<ChoiceScreen> ChoiceScreen::create(const SongMedia& m, const Engine& en, SDL_Renderer* ren, const std::string& lang, const std::string& titleId, const std::vector<std::string>& optionIds, std::string* error) {
  auto fail = [&](const std::string& e) -> std::unique_ptr<ChoiceScreen> { if (error) *error = e; return nullptr; };
  if (optionIds.empty()) return fail("no options");
  auto im = std::make_unique<Impl>(); Impl& s = *im; s.ren = ren;
  if (auto p = en.point("Common_MenuTitlePos")) s.titlePos = *p;
  if (auto p = en.point("Common_MenuOptionNamePos")) s.namePos = *p;
  for (const std::string& l : {lang, std::string("english")}) {
    auto te = m.eeEntry("strings\\common\\misc\\" + l, "txt"), ie = m.eeEntry("strings\\common\\misc\\ids", "txt"); if (!te || !ie) continue;
    auto t = parseStrings(*te); auto d = parseStringIds(*ie); if (t && d) { s.tab = std::move(*t); s.ids = std::move(*d); break; }
  }
  if (!s.tab) return fail("string tables not available");
  if (auto e = m.eeEntry("menustyle\\colours", "xml")) if (auto c = parseColours(*e)) s.col = std::move(*c);
  if (!s.fTitle.load(ren, m, "helv_bold_36pt_ordered") || !s.fItem.load(ren, m, "helv_bold_21pt_ordered") || !s.fSmall.load(ren, m, "helv_reg_16pt_ordered")) return fail("game fonts not available");
  s.title = titleId; s.opts = optionIds;
  return std::unique_ptr<ChoiceScreen>(new ChoiceScreen(std::move(im)));
}
void ChoiceScreen::select(int i) { const int n = int(p_->opts.size()); p_->sel = (i % n + n) % n; }
int ChoiceScreen::selected() const { return p_->sel; }
int ChoiceScreen::count() const { return int(p_->opts.size()); }
void ChoiceScreen::draw() {
  Impl& s = *p_; SDL_Renderer* ren = s.ren; auto c = s.col.find("Background"); const uint32_t bg = c == s.col.end() ? 0xfff2f2f2u : c->second;
  SDL_SetRenderDrawColor(ren, Uint8(bg & 255), Uint8(bg >> 8 & 255), Uint8(bg >> 16 & 255), 255); SDL_RenderClear(ren);
  s.fTitle.draw(ren, s.str(s.title), float(s.titlePos.first), float(s.titlePos.second) - s.fTitle.f->lineHeight(), 1.0f, 175, 175, 180);
  for (size_t i = 0; i < s.opts.size(); i++) { const bool on = int(i) == s.sel; const Uint8 k = on ? 30 : 150;
    s.fItem.draw(ren, s.str(s.opts[i]), float(s.namePos.first), float(s.namePos.second) + 44.0f * float(i), 1.0f, k, k, k); }
  const float sc = 0.8f, y = 512 - 28; const std::string nv = s.str("SING_LEGEND_NAVIGATE"), se = s.str("SING_LEGEND_SELECT"), q = s.str("SING_LEGEND_BACK");
  s.fSmall.draw(ren, nv, 60, y, sc, 70, 70, 80); s.fSmall.draw(ren, se, (640 - s.fSmall.width(se, sc)) / 2, y, sc, 70, 70, 80); s.fSmall.draw(ren, q, 640 - 60 - s.fSmall.width(q, sc), y, sc, 70, 70, 80);
}
}
