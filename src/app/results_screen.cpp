#include "app/results_screen.hpp"
#include "app/gfont.hpp"
#include "app/hud_art.hpp"
#include "media/sprites.hpp"
#include "media/strings.hpp"
#include "media/swf_movie.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
namespace kc {
namespace {
constexpr double kCount = 1.6;   // seconds for numbers/bars to reach their values
const char* kRatingIds[9] = {"SING_RATING_DEAF", "SING_RATING_WANNABE", "SING_RATING_AMATEUR", "SING_RATING_BACKING_SINGER", "SING_RATING_RISING",
                             "SING_RATING_LEAD_SINGER", "SING_RATING_HIT_ARTIST", "SING_RATING_SUPERSTAR", "SING_RATING_SINGSTAR"};
constexpr uint32_t kRankFrom[9] = {0, 1000, 2000, 3000, 4500, 6000, 7500, 8500, 9500};
using Rgb = std::array<Uint8, 3>;
// <COLOUR NAME="X" REF="Y"> entries of the `colourset` document (names that point at base colours).
std::map<std::string, std::string> parseRefs(const std::string& x) {
  std::map<std::string, std::string> r;
  for (size_t p = 0; (p = x.find("<COLOUR ", p)) != std::string::npos;) {
    const size_t e = x.find('>', p); if (e == std::string::npos) break; const std::string tag = x.substr(p, e - p); p = e;
    auto get = [&](const char* k) { const std::string key = std::string(k) + "=\""; size_t a = tag.find(key); if (a == std::string::npos) return std::string(); a += key.size(); const size_t b = tag.find('"', a); return b == std::string::npos ? std::string() : tag.substr(a, b - a); };
    const std::string n = get("NAME"), ref = get("REF"); if (!n.empty() && !ref.empty() && r.size() < 4096) r[n] = ref;
  }
  return r;
}
}
struct ResultsScreen::Impl {
  SDL_Renderer* ren = nullptr; const SongMedia* media = nullptr; ResultsData d;
  std::optional<StringTable> tab; std::optional<StringIds> ids; std::map<std::string, uint32_t> col; std::map<std::string, std::string> refs;
  GFont fTitle, fBig, fItem, fSmall; HudArt art; bool haveArt = false;
  struct Rank { std::optional<SwfMovie> mv; SDL_Texture* tex = nullptr; int w = 0, h = 0; bool dirty = true; };
  Rank rank[2]; double clock = 0, acc = 0;
  ~Impl() { for (auto& r : rank) if (r.tex) SDL_DestroyTexture(r.tex); }
  std::string str(const char* n) const { const std::string* s = tab->byId(*ids, n); return s ? *s : std::string(n); }
  Rgb colour(const std::string& n, Rgb def) const {
    std::string k = n; for (int i = 0; i < 4; i++) { auto r = refs.find(k); if (r == refs.end()) break; k = r->second; }
    auto it = col.find(k); if (it == col.end()) return def; return {Uint8(it->second & 255), Uint8(it->second >> 8 & 255), Uint8(it->second >> 16 & 255)};
  }
};
ResultsScreen::ResultsScreen(std::unique_ptr<Impl> i) : p_(std::move(i)) {}
ResultsScreen::~ResultsScreen() = default;
int ResultsScreen::rankFor(uint32_t s) { int r = 0; for (int i = 0; i < 9; i++) if (s >= kRankFrom[i]) r = i; return r; }
std::unique_ptr<ResultsScreen> ResultsScreen::create(const SongMedia& m, SDL_Renderer* ren, const std::string& lang, const ResultsData& d, std::string* error) {
  auto fail = [&](const std::string& e) -> std::unique_ptr<ResultsScreen> { if (error) *error = e; return nullptr; };
  auto im = std::make_unique<Impl>(); Impl& s = *im; s.ren = ren; s.media = &m; s.d = d; s.d.players = std::clamp(d.players, 1, 2);
  for (const std::string& l : {lang, std::string("english")}) {
    auto te = m.eeEntry("strings\\common\\misc\\" + l, "txt"), ie = m.eeEntry("strings\\common\\misc\\ids", "txt"); if (!te || !ie) continue;
    auto t = parseStrings(*te); auto i2 = parseStringIds(*ie); if (t && i2) { s.tab = std::move(*t); s.ids = std::move(*i2); break; }
  }
  if (!s.tab) return fail("string tables not available");
  for (const char* e : {"colours", "menustyle\\colours"}) if (auto x = m.eeEntry(e, "xml")) if (auto c = parseColours(*x)) for (auto& [k, v] : *c) s.col.emplace(k, v);
  if (auto x = m.eeEntry("colourset", "xml")) if (x->size() <= (1u << 20)) { std::string buf(x->size(), '\0'); if (auto r = x->readAt(0, buf.data(), buf.size()); r && *r == buf.size()) s.refs = parseRefs(buf); }
  if (!s.fTitle.load(ren, m, "helv_bold_36pt_ordered") || !s.fBig.load(ren, m, "helv_bold_30pt_ordered") || !s.fItem.load(ren, m, "helv_bold_21pt_ordered") || !s.fSmall.load(ren, m, "helv_reg_16pt_ordered")) return fail("game fonts not available");
  s.haveArt = s.art.load(ren, m);
  for (int i = 0; i < s.d.players; i++) {
    const int rk = rankFor(s.d.p[i].score) + 1;
    if (auto e = m.eeEntry("flash\\rank_icon_" + std::to_string(rk), "swf")) if (auto mv = SwfMovie::load(*e)) {
      s.rank[i].mv = std::move(*mv); s.rank[i].mv->reset(); s.rank[i].w = 160; s.rank[i].h = std::max(1, 160 * s.rank[i].mv->stageHeight() / std::max(1, s.rank[i].mv->stageWidth()));
      s.rank[i].tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, s.rank[i].w, s.rank[i].h);
      if (s.rank[i].tex) { SDL_SetTextureBlendMode(s.rank[i].tex, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(s.rank[i].tex, SDL_SCALEMODE_LINEAR); }
    }
  }
  return std::unique_ptr<ResultsScreen>(new ResultsScreen(std::move(im)));
}
void ResultsScreen::advance(double dt) {
  Impl& s = *p_; s.clock += dt; s.acc += dt;
  for (auto& r : s.rank) if (r.mv) { const double fps = r.mv->frameRate() > 0 ? r.mv->frameRate() : 50; double a = s.acc; (void)a; (void)fps; }
  const double fps = 50; while (s.acc >= 1.0 / fps) { s.acc -= 1.0 / fps; for (auto& r : s.rank) if (r.mv && r.mv->playing()) { r.mv->tick(); r.dirty = true; } }
}
double ResultsScreen::time() const { return p_->clock; }
void ResultsScreen::draw() {
  Impl& s = *p_; SDL_Renderer* ren = s.ren; const Rgb bg = s.colour("Background", {242, 242, 242}), text = s.colour("ScoreTextCol", {65, 65, 70});
  SDL_SetRenderDrawColor(ren, bg[0], bg[1], bg[2], 255); SDL_RenderClear(ren);
  const double k = 1.0 - std::pow(1.0 - std::min(1.0, s.clock / kCount), 3.0);   // ease-out count-up
  s.fTitle.draw(ren, s.str(s.tab->byId(*s.ids, "PTM_SONG_SCORE") ? "PTM_SONG_SCORE" : "SING_SCORE"), 35, 28, 1.0f, 175, 175, 180);
  s.fSmall.draw(ren, s.d.song, 35, 92, 1.0f, text[0], text[1], text[2]);
  const bool two = s.d.players == 2;
  for (int pi = 0; pi < s.d.players; pi++) {
    const auto& P = s.d.p[pi]; const std::string side = pi == 0 ? "ScoreP1" : "ScoreP2";
    const float x0 = two ? 35.f + 305.f * float(pi) : 60.f;
    const Rgb nameC = s.colour(side + "PlayerCol", {64, 108, 146}), notesC = s.colour(side + "NotesCol", {142, 187, 216}), goldC = s.colour(side + "GoldenCol", {64, 108, 146}),
              rapC = s.colour(side + "RapCol", {180, 210, 230}), backC = s.colour(side + "BarCol", {219, 233, 242});
    s.fItem.draw(ren, s.d.p[pi].name.empty() ? s.str(pi == 0 ? "SING_PLAYER_1" : "SING_PLAYER_2") : s.d.p[pi].name, x0, 140, 1.0f, nameC[0], nameC[1], nameC[2]);
    struct Row { const char* id; uint32_t v; Rgb c; } rows[3] = {{"SING_NOTES", P.notes, notesC}, {"SING_GOLDEN_NOTES", P.golden, goldC}, {"SING_RAP_NOTES", P.rap, rapC}};
    float y = 182; const float rowW = two ? 150.f : 190.f;
    for (auto& r : rows) {
      if (std::string(r.id) == "SING_RAP_NOTES" && r.v == 0) continue;
      const uint32_t shown = P.maxPoints ? uint32_t(std::lround(double(r.v) * 10000.0 / P.maxPoints * k)) : 0;   // on the same 0..10000 scale as the total
      s.fSmall.draw(ren, s.str(r.id), x0, y + 4, 1.0f, text[0], text[1], text[2]);
      char b[16]; std::snprintf(b, sizeof b, "%u", shown); const float w = s.fItem.width(b, 1.0f);
      const SDL_FRect box{x0 + rowW - std::max(w + 14, 66.f), y - 2, std::max(w + 14, 66.f), 30}; SDL_SetRenderDrawColor(ren, r.c[0], r.c[1], r.c[2], 255); SDL_RenderFillRect(ren, &box);
      s.fItem.draw(ren, b, box.x + box.w - w - 7, y, 1.0f, 255, 255, 255); y += 40;
    }
    SDL_SetRenderDrawColor(ren, text[0], text[1], text[2], 255); const SDL_FRect line{x0, y + 2, rowW, 2}; SDL_RenderFillRect(ren, &line);
    s.fSmall.draw(ren, s.str("SING_TOTAL"), x0, y + 18, 1.0f, text[0], text[1], text[2]);
    char tb[16]; std::snprintf(tb, sizeof tb, "%u", uint32_t(std::lround(P.score * k))); s.fBig.draw(ren, tb, x0 + rowW - s.fBig.width(tb, 1.0f), y + 8, 1.0f, nameC[0], nameC[1], nameC[2]);
    // stacked vertical bar, bottom-up: golden, notes, rap on the same 0..10000 scale; back bar = full scale
    const float bx = two ? x0 + rowW + 14.f : 375.f, bw = two ? 36.f : 70.f, bh = two ? 220.f : 300.f, by = 130;
    SDL_SetRenderDrawColor(ren, backC[0], backC[1], backC[2], 255); const SDL_FRect back{bx, by, bw, bh}; SDL_RenderFillRect(ren, &back);
    float top = by + bh; const struct { uint32_t v; Rgb c; } seg[3] = {{P.golden, goldC}, {P.notes, notesC}, {P.rap, rapC}};
    for (auto& g : seg) { const float h = P.maxPoints ? float(double(g.v) / P.maxPoints * k * bh) : 0.f; if (h <= 0) continue; SDL_SetRenderDrawColor(ren, g.c[0], g.c[1], g.c[2], 255); const SDL_FRect f{bx, top - h, bw, h}; SDL_RenderFillRect(ren, &f); top -= h; }
    // rank: the disc's rank_icon_N movie, rating text, stars for the higher ranks (anims\star0..8 at 8 fps like the game's StarAnim)
    const int rk = rankFor(P.score); const float rx = x0, ry = y + 70;
    auto& R = s.rank[pi];
    if (R.mv && R.tex) { if (R.dirty) { auto px = R.mv->render(R.w, R.h, true); SDL_UpdateTexture(R.tex, nullptr, px.data(), R.w * 4); R.dirty = false; }
      const float sc = two ? 0.55f : 0.7f; const SDL_FRect d{rx, ry, R.w * sc, R.h * sc}; SDL_RenderTexture(ren, R.tex, nullptr, &d); }
    s.fItem.draw(ren, s.str(kRatingIds[rk]), rx + (two ? 96.f : 120.f), ry + 20, two ? 0.8f : 1.0f, nameC[0], nameC[1], nameC[2]);
    if (s.haveArt && rk >= 4 && s.clock > kCount) for (int j = 0; j < rk - 3; j++) {
      const int fr = int((s.clock - kCount) * 8.0 + j * 3) % 9; s.art.animFrame("star" + std::to_string(fr), rx + (two ? 96.f : 120.f) + 26.f * float(j), ry + 64, 30, {255, 255, 255}, 255); }
  }
  const float sc = 0.8f, ly = kH - 28; const std::string se = s.str("SING_LEGEND_SELECT");
  s.fSmall.draw(ren, se, (kW - s.fSmall.width(se, sc)) / 2, ly, sc, 70, 70, 80);
}
}
