#include "app/song_list_screen.hpp"
#include "media/tx2.hpp"
#include "app/gfont.hpp"
#include "core/song_catalog.hpp"
#include "core/song_subsets.hpp"
#include "media/sprites.hpp"
#include "media/strings.hpp"
#include "media/tga.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
namespace kc {
namespace {
bool readAll(const IReadOnlySource& s, std::string& out, uint64_t cap) { if (s.size() > cap) return false; out.assign(s.size(), '\0'); auto r = s.readAt(0, out.data(), out.size()); return r && *r == out.size(); }
}
struct SongListScreen::Impl {
  SDL_Renderer* ren = nullptr; const SongMedia* media = nullptr;
  std::optional<StringTable> tab; std::optional<StringIds> ids; std::map<std::string, uint32_t> col; std::map<std::string, Sprite> covers;
  std::vector<SongInfo> songs;                       // in carousel order
  std::map<std::string, SDL_Texture*> pages; GFont fTitle, fItem, fSmall;
  std::pair<double, double> carouselPos{320, 215}, titlePos{35, 403}, subPos{53, 430};
  double rate = 10, pos = 0, clock = 0; int sel = 0;
  ~Impl() { for (auto& [k, t] : pages) if (t) SDL_DestroyTexture(t); }
  std::string str(const char* n) const { const std::string* s = tab->byId(*ids, n); return s ? *s : std::string(n); }
  SDL_Texture* page(const std::string& name) {
    auto it = pages.find(name); if (it != pages.end()) return it->second;
    SDL_Texture* t = nullptr;
    auto upload = [&](uint32_t w, uint32_t h, const uint8_t* px) {
      t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, int(w), int(h));
      if (t) { SDL_UpdateTexture(t, nullptr, px, int(w) * 4); SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR); }
    };
    // Cover pages are tga on SINGSTAR_SP_POL and tx2 on SINGSTAR_80S.
    if (auto e = media->eeEntry("export\\textures\\" + name, "tga")) { if (e->size() <= (4u << 20)) if (auto img = parseTga(*e)) upload(img->width, img->height, img->rgba.data()); }
    else if (auto e2 = media->eeEntry("export\\textures\\" + name, "tx2")) if (auto img = parseTx2(*e2)) { const auto px = img->rgba(); upload(img->width, img->height, px.data()); }
    return pages[name] = t;
  }
};
SongListScreen::SongListScreen(std::unique_ptr<Impl> i) : p_(std::move(i)) {}
SongListScreen::~SongListScreen() = default;
std::unique_ptr<SongListScreen> SongListScreen::create(const SongMedia& m, const Engine& en, SDL_Renderer* ren, const std::string& lang, std::string* error) {
  auto fail = [&](const std::string& e) -> std::unique_ptr<SongListScreen> { if (error) *error = e; return nullptr; };
  auto im = std::make_unique<Impl>(); Impl& s = *im; s.ren = ren; s.media = &m;
  if (auto p = en.point("Common_SongCarouselPos")) s.carouselPos = *p;
  if (auto p = en.point("Common_SongSelectTitle")) s.titlePos = *p;
  if (auto p = en.point("Common_SongSelectSubTitle")) s.subPos = *p;
  if (en.momentumRate > 0) s.rate = en.momentumRate;
  for (const std::string& l : {lang, std::string("english")}) {
    auto te = m.eeEntry("strings\\common\\misc\\" + l, "txt"), ie = m.eeEntry("strings\\common\\misc\\ids", "txt"); if (!te || !ie) continue;
    auto t = parseStrings(*te); auto d = parseStringIds(*ie); if (t && d) { s.tab = std::move(*t); s.ids = std::move(*d); break; }
  }
  if (!s.tab) return fail("string tables not available");
  if (auto e = m.eeEntry("menustyle\\colours", "xml")) if (auto c = parseColours(*e)) s.col = std::move(*c);
  // newest export version present
  int ver = 0; std::string songsXml, listsXml;
  for (int v = 9; v >= 2 && !ver; v--) if (auto e = m.eeEntry("export\\songs_" + std::to_string(v) + "_0", "xml")) if (readAll(*e, songsXml, 1u << 20)) ver = v;
  if (!ver) return fail("song catalog (export\\songs_N_0) not found");
  auto cat = parseSongSet(songsXml); if (!cat || cat->empty()) return fail("song catalog unreadable");
  if (auto e = m.eeEntry("export\\songlists_" + std::to_string(ver), "xml")) if (readAll(*e, listsXml, 1u << 20)) if (auto sub = parseSongSubsets(listsXml)) for (auto& g : *sub) if (g.name == "Carousel") for (uint32_t id : g.ids) for (auto& sg : *cat) if (sg.id == id) { s.songs.push_back(sg); break; }
  if (s.songs.empty()) s.songs = *cat;   // no carousel order: catalog order
  if (auto e = m.eeEntry("export\\covers", "xml")) if (auto v = parseSprites(*e)) for (auto& sp : *v) s.covers[sp.name] = sp;
  if (!s.fTitle.load(ren, m, "helv_bold_36pt_ordered") || !s.fItem.load(ren, m, "helv_bold_21pt_ordered") || !s.fSmall.load(ren, m, "helv_reg_16pt_ordered")) return fail("game fonts not available");
  return std::unique_ptr<SongListScreen>(new SongListScreen(std::move(im)));
}
void SongListScreen::advance(double dt) {
  Impl& s = *p_; s.clock += dt; const int n = int(s.songs.size());
  // eased scroll along the shortest way round the ring; the rate is the game's Menus.SetMomentumRate
  double d = s.sel - s.pos; if (d > n / 2.0) d -= n; else if (d < -n / 2.0) d += n;
  s.pos += d * std::min(1.0, s.rate * dt); if (s.pos < 0) s.pos += n; if (s.pos >= n) s.pos -= n;
  if (std::fabs(d) < 1e-3) s.pos = s.sel;
}
void SongListScreen::select(int i) { const int n = int(p_->songs.size()); p_->sel = (i % n + n) % n; }
int SongListScreen::selected() const { return p_->sel; }
int SongListScreen::count() const { return int(p_->songs.size()); }
uint32_t SongListScreen::songId(int i) const { return p_->songs[size_t(i)].id; }
std::string SongListScreen::songLabel(int i) const { auto& g = p_->songs[size_t(i)]; return g.artist + " - " + g.title; }
void SongListScreen::draw() {
  Impl& s = *p_; SDL_Renderer* ren = s.ren; const int n = int(s.songs.size());
  auto cc = s.col.find("Background"); const uint32_t bgc = cc == s.col.end() ? 0xfff2f2f2u : cc->second;
  SDL_SetRenderDrawColor(ren, Uint8(bgc & 255), Uint8(bgc >> 8 & 255), Uint8(bgc >> 16 & 255), 255); SDL_RenderClear(ren);
  s.fItem.draw(ren, s.str("SING_TRACK_SELECT"), 35, 30, 1.0f, 175, 175, 180);
  // covers, far ones first; offset d from the scroll position (shortest way round)
  std::vector<std::pair<double, int>> order;
  for (int i = 0; i < n; i++) { double d = i - s.pos; if (d > n / 2.0) d -= n; else if (d < -n / 2.0) d += n; if (std::fabs(d) <= 2.6) order.emplace_back(d, i); }
  std::sort(order.begin(), order.end(), [](auto& a, auto& b) { return std::fabs(a.first) > std::fabs(b.first); });
  for (auto& [d, i] : order) {
    const double a = std::fabs(d); const float size = float(170 * (1.0 - 0.28 * std::min(a, 2.0))), cx = float(s.carouselPos.first + d * 190 * (1.0 - 0.15 * std::min(a, 1.0))), cy = float(s.carouselPos.second);
    const SDL_FRect dst{cx - size / 2, cy - size / 2, size, size}; const Uint8 shade = Uint8(255 - std::min(a, 2.0) * 60);
    auto it = s.covers.find("cover_" + std::to_string(s.songs[size_t(i)].id)); SDL_Texture* t = it == s.covers.end() ? nullptr : s.page(it->second.texture);
    if (t) { const SDL_FRect src{float(it->second.u), float(it->second.v), float(it->second.w), float(it->second.h)}; SDL_SetTextureColorMod(t, shade, shade, shade); SDL_RenderTexture(ren, t, &src, &dst); }
    else { SDL_SetRenderDrawColor(ren, 200, 200, 205, 255); SDL_RenderFillRect(ren, &dst); }   // no cover listed for this song
  }
  const SongInfo& cur = s.songs[size_t(s.sel)];
  s.fItem.draw(ren, cur.title, float(s.titlePos.first), float(s.titlePos.second), 1.0f, 30, 30, 30);
  s.fSmall.draw(ren, cur.artist, float(s.subPos.first), float(s.subPos.second), 1.0f, 70, 70, 80);
  const float sc = 0.8f, y = 512 - 28; const std::string se = s.str("SING_LEGEND_SELECT"), q = s.str("SING_LEGEND_BACK"), nv = s.str("SING_LEGEND_NAVIGATE");
  s.fSmall.draw(ren, nv, 60, y, sc, 70, 70, 80); s.fSmall.draw(ren, se, (640 - s.fSmall.width(se, sc)) / 2, y, sc, 70, 70, 80); s.fSmall.draw(ren, q, 640 - 60 - s.fSmall.width(q, sc), y, sc, 70, 70, 80);
}
}
