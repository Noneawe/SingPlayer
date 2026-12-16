#include "app/mic_assign_screen.hpp"
#include "app/gfont.hpp"
#include "media/sprites.hpp"
#include "media/strings.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <optional>
#include <vector>
namespace kc {
struct MicAssignScreen::Impl {
  SDL_Renderer* ren = nullptr; std::optional<StringTable> tab; std::optional<StringIds> ids; std::map<std::string, uint32_t> col; GFont fTitle, fItem, fSmall;
  std::pair<double, double> titlePos{35, 181}, namePos{55, 228}; int players = 1;
  SDL_AudioStream* st = nullptr; std::string device; int ch = 0, rate = 48000; std::array<double, 2> level{-120, -120}; std::array<int, 2> map{0, 1}; bool audioInit = false;
  std::string str(const char* n) const { const std::string* s = tab->byId(*ids, n); return s ? *s : std::string(n); }
  ~Impl() { if (st) SDL_DestroyAudioStream(st); if (audioInit) SDL_QuitSubSystem(SDL_INIT_AUDIO); }
};
MicAssignScreen::MicAssignScreen(std::unique_ptr<Impl> i) : p_(std::move(i)) {}
MicAssignScreen::~MicAssignScreen() = default;
std::unique_ptr<MicAssignScreen> MicAssignScreen::create(const SongMedia& m, const Engine& en, SDL_Renderer* ren, const std::string& lang, int players, bool openDevice, std::string* error) {
  auto fail = [&](const std::string& e) -> std::unique_ptr<MicAssignScreen> { if (error) *error = e; return nullptr; };
  auto im = std::make_unique<Impl>(); Impl& s = *im; s.ren = ren; s.players = std::clamp(players, 1, 2);
  if (auto p = en.point("Common_MenuTitlePos")) s.titlePos = *p;
  if (auto p = en.point("Common_MenuOptionNamePos")) s.namePos = *p;
  for (const std::string& l : {lang, std::string("english")}) {
    auto te = m.eeEntry("strings\\common\\misc\\" + l, "txt"), ie = m.eeEntry("strings\\common\\misc\\ids", "txt"); if (!te || !ie) continue;
    auto t = parseStrings(*te); auto d = parseStringIds(*ie); if (t && d) { s.tab = std::move(*t); s.ids = std::move(*d); break; }
  }
  if (!s.tab) return fail("string tables not available");
  if (auto e = m.eeEntry("menustyle\\colours", "xml")) if (auto c = parseColours(*e)) s.col = std::move(*c);
  if (!s.fTitle.load(ren, m, "helv_bold_36pt_ordered") || !s.fItem.load(ren, m, "helv_bold_21pt_ordered") || !s.fSmall.load(ren, m, "helv_reg_16pt_ordered")) return fail("game fonts not available");
  if (openDevice) {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) return fail(std::string("audio init: ") + SDL_GetError());
    s.audioInit = true;
    int n = 0; SDL_AudioDeviceID* ids = SDL_GetAudioRecordingDevices(&n); SDL_AudioDeviceID pick = 0;
    for (int i = 0; i < n && !pick; i++) { const char* nm = SDL_GetAudioDeviceName(ids[i]); if (nm && (std::strstr(nm, "SingStar") || std::strstr(nm, "USBMIC"))) pick = ids[i]; }
    if (!pick && n > 0) pick = ids[0];
    SDL_free(ids);
    if (pick) {   // no device is a normal state here: the screen then shows "not detected"
      SDL_AudioSpec nat{}; SDL_GetAudioDeviceFormat(pick, &nat, nullptr); s.ch = std::clamp(nat.channels, 1, 8); s.rate = nat.freq > 0 ? nat.freq : 48000;
      SDL_AudioSpec want{SDL_AUDIO_F32, s.ch, s.rate};
      s.st = SDL_OpenAudioDeviceStream(pick, &want, nullptr, nullptr);
      if (s.st) { s.device = SDL_GetAudioDeviceName(pick); SDL_ResumeAudioStreamDevice(s.st); }
    }
  } else s.ch = 2;
  return std::unique_ptr<MicAssignScreen>(new MicAssignScreen(std::move(im)));
}
void MicAssignScreen::advance(double dt) {
  Impl& s = *p_; std::array<double, 2> fall{}; (void)fall;
  for (auto& l : s.level) l = std::max(-120.0, l - 40.0 * dt);   // meters fall 40 dB/s
  if (!s.st || s.ch < 1) return;
  std::vector<float> buf(4096 * size_t(s.ch));
  for (;;) {
    const int got = SDL_GetAudioStreamData(s.st, buf.data(), int(buf.size() * sizeof(float))); if (got <= 0) break;
    const size_t frames = size_t(got) / sizeof(float) / size_t(s.ch); if (!frames) break;
    for (int c = 0; c < std::min(s.ch, 2); c++) {
      double sq = 0; for (size_t f = 0; f < frames; f++) { const double v = buf[f * size_t(s.ch) + size_t(c)]; sq += v * v; }
      const double db = 10 * std::log10(std::max(sq / double(frames), 1e-12)); s.level[size_t(c)] = std::max(s.level[size_t(c)], db);
    }
  }
}
void MicAssignScreen::swap() { std::swap(p_->map[0], p_->map[1]); }
void MicAssignScreen::setLevelsForTest(double a, double b) { p_->level = {a, b}; }
int MicAssignScreen::channelOf(int player) const { return p_->map[size_t(std::clamp(player, 0, 1))]; }
bool MicAssignScreen::active(int c) const { return c >= 0 && c < 2 && p_->level[size_t(c)] > kActiveDb; }
int MicAssignScreen::channels() const { return p_->ch; }
const std::string& MicAssignScreen::deviceName() const { return p_->device; }
void MicAssignScreen::draw() {
  Impl& s = *p_; SDL_Renderer* ren = s.ren; auto c = s.col.find("Background"); const uint32_t bg = c == s.col.end() ? 0xfff2f2f2u : c->second;
  SDL_SetRenderDrawColor(ren, Uint8(bg & 255), Uint8(bg >> 8 & 255), Uint8(bg >> 16 & 255), 255); SDL_RenderClear(ren);
  s.fTitle.draw(ren, s.str("SING_MIC_CALIB"), float(s.titlePos.first), float(s.titlePos.second) - s.fTitle.f->lineHeight(), 1.0f, 175, 175, 180);
  std::string blue = s.str("SING_BLUE_MIC"), red = s.str("SING_RED_MIC");
  if (red.rfind(blue, 0) == 0) red.erase(0, blue.size());                 // the disc's red string carries both labels
  red.erase(0, red.find_first_not_of(" \t")); while (!red.empty() && (red.back() == ' ' || red.back() == '\t')) red.pop_back();
  struct Row { const char* player; const std::string* label; uint8_t r, g, b; } rows[2] = {{"SING_PLAYER_ONE", &blue, 40, 110, 230}, {"SING_PLAYER_TWO", &red, 230, 50, 50}};
  const bool haveDev = s.st != nullptr || s.ch > 0;
  for (int p = 0; p < 2; p++) {
    const float y = float(s.namePos.second) + 78.0f * float(p); const bool used = p < s.players; const Uint8 k = used ? 30 : 160;
    s.fItem.draw(ren, s.str(rows[p].player) + " - " + *rows[p].label, float(s.namePos.first), y, 1.0f, k, k, k);
    const int chn = s.map[size_t(p)]; const double db = s.level[size_t(chn)]; const bool on = db > kActiveDb;
    const SDL_FRect box{float(s.namePos.first), y + 34, 360, 14}; SDL_SetRenderDrawColor(ren, 215, 215, 220, 255); SDL_RenderFillRect(ren, &box);
    const float fill = float(std::clamp((db + 60.0) / 60.0, 0.0, 1.0)) * box.w; const SDL_FRect bar{box.x, box.y, fill, box.h};
    SDL_SetRenderDrawColor(ren, rows[p].r, rows[p].g, rows[p].b, 255); SDL_RenderFillRect(ren, &bar);
    char tag[64]; std::snprintf(tag, sizeof tag, "ch%d  %.0f dB", chn, std::max(db, -99.0));
    s.fSmall.draw(ren, tag, box.x + box.w + 14, y + 30, 0.9f, 70, 70, 80);
    if (!on && used && haveDev) s.fSmall.draw(ren, s.str("SING_NO_MIC"), float(s.namePos.first), y + 54, 0.8f, 190, 60, 60);
  }
  if (!s.st) s.fSmall.draw(ren, s.str("SING_CONNECT_MIC"), 55, 400, 0.7f, 190, 60, 60);
  const float sc = 0.8f, y = 512 - 28; const std::string nv = s.str("SING_LEGEND_NAVIGATE"), se = s.str("SING_LEGEND_SELECT"), q = s.str("SING_LEGEND_BACK");
  s.fSmall.draw(ren, nv, 60, y, sc, 70, 70, 80); s.fSmall.draw(ren, se, (640 - s.fSmall.width(se, sc)) / 2, y, sc, 70, 70, 80); s.fSmall.draw(ren, q, 640 - 60 - s.fSmall.width(q, sc), y, sc, 70, 70, 80);
}
}
