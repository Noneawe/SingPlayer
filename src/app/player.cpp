// Minimal vertical slice: plays one song's video + stereo audio straight from the disc.
// Audio sample clock is the master; video shows frame floor(clock * 25). No file is written; frames live in RAM only.
#include "audio/calibration.hpp"
#include "audio/mib_stream.hpp"
#include "audio/pitch_yin.hpp"
#include "core/melody.hpp"
#include "core/scoring.hpp"
#include "app/gfont.hpp"
#include "app/hud_art.hpp"
#include "app/results_screen.hpp"
#include "media/game_font.hpp"
#include "media/song_media.hpp"
#include "video/ipu_decoder.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <string>
#include <vector>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <optional>
#include <sstream>
#include <thread>
// Development-only capture (build with -DKC_DEV_CAPTURE=ON). Writes decoded media to a directory the developer names;
// the caller must delete it afterwards. Never compiled into normal builds (CLAUDE.md media policy; dev exception granted by the owner).
#ifdef KC_DEV_CAPTURE
#include <cstring>
#endif
using namespace kc;
// Observed on disc: a syllable that continues into the next one ends in " -" (a note that is only "-" holds the previous syllable); rests have empty
// lyrics; any other lyric is a word end and is followed by one space. Edge dashes and the space before a dash are not shown.
static std::string lyricText(const std::string& l) {
  if (l.empty()) return {};
  std::string t = l; bool cont = false;
  while (!t.empty() && (t.back() == '-' || t.back() == ' ')) { cont = cont || t.back() == '-'; t.pop_back(); }
  size_t i = 0; while (i < t.size() && (t[i] == '-' || t[i] == ' ')) i++;
  t.erase(0, i);
  return cont || t.empty() ? t : t + " ";
}
using Clock = std::chrono::steady_clock;

int main(int argc, char** argv) {
  std::string label; bool showResults = false; double resultsSecs = 0;   // results screen: shown after the song ends (or with --show-results); label = "Artist - Title" for display
  const char* src = nullptr; const char* id = nullptr; const char* menu = nullptr; double autoQuit = 0;
  const char* micName = nullptr; int micChannel = -1, micChannel2 = -1, player = 1, nPl = 1, synthMute = 0; bool offsetGiven = false; double micOffsetMs = 0, chartOffsetMs = 0; bool synth = false; std::string singer; Difficulty diff = Difficulty::Medium;
#ifdef KC_DEV_CAPTURE
  const char* devDir = nullptr; double shotAt = -1, audioSecs = 0;
#endif
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--source" && i + 1 < argc) src = argv[++i];
    else if (a == "--song" && i + 1 < argc) id = argv[++i];
    else if (a == "--menu" && i + 1 < argc) menu = argv[++i];
    else if (a == "--seconds" && i + 1 < argc) autoQuit = std::atof(argv[++i]);
    else if (a == "--mic" && i + 1 < argc) micName = argv[++i];
    else if (a == "--mic-channel" && i + 1 < argc) micChannel = std::atoi(argv[++i]);
    else if (a == "--mic-offset-ms" && i + 1 < argc) { micOffsetMs = std::atof(argv[++i]); offsetGiven = true; }
    else if (a == "--player" && i + 1 < argc) player = std::atoi(argv[++i]);
    else if (a == "--players" && i + 1 < argc) nPl = std::atoi(argv[++i]);
    else if (a == "--mic-channel2" && i + 1 < argc) micChannel2 = std::atoi(argv[++i]);
    else if (a == "--synth-mute" && i + 1 < argc) synthMute = std::atoi(argv[++i]);
    else if (a == "--chart-offset-ms" && i + 1 < argc) chartOffsetMs = std::atof(argv[++i]);
    else if (a == "--synth") synth = true;
    else if (a == "--label" && i + 1 < argc) label = argv[++i];
    else if (a == "--show-results") showResults = true;
    else if (a == "--results-seconds" && i + 1 < argc) resultsSecs = std::atof(argv[++i]);
    else if (a == "--singer" && i + 1 < argc) singer = argv[++i];
    else if (a == "--difficulty" && i + 1 < argc) { std::string d = argv[++i]; diff = d == "easy" ? Difficulty::Easy : d == "hard" ? Difficulty::Hard : Difficulty::Medium; }
#ifdef KC_DEV_CAPTURE
    else if (a == "--dev-out" && i + 1 < argc) devDir = argv[++i];
    else if (a == "--dev-shot-at" && i + 1 < argc) shotAt = std::atof(argv[++i]);
    else if (a == "--dev-audio-secs" && i + 1 < argc) audioSecs = std::atof(argv[++i]);
#endif
  }
  if (!src || (!id && !menu) || (id && menu)) { std::fputs("usage: karaoke-play --source <iso|/dev/srN> (--song <id> | --menu <gameintro|credits|localintro>) [--seconds N] [--mic <name substring> [--mic-channel N [--mic-channel2 N]] [--players 1|2] [--player 1|2] [--mic-offset-ms X]] [--synth] [--singer \"Solo 1\"] [--difficulty easy|medium|hard] [--chart-offset-ms X]\n", stderr); return 2; }
  auto m = menu ? SongMedia::openMenu(src, menu) : SongMedia::open(src, id);
  if (!m) { std::fprintf(stderr, "song media open failed (err %d)\n", (int)m.error()); return 1; }
  auto mih = parseMih((*m)->mih());
  auto vid = IpuVideo::open((*m)->ipu(), (*m)->idx());
  if (!mih || !vid) { std::fputs("media header parse failed\n", stderr); return 1; }
  if (mih->channels < 2 || mih->sampleRate != 48000) { std::fputs("unsupported audio layout\n", stderr); return 1; }
  const int rate = int(mih->sampleRate);
  // Note chart: parsed into RAM only (lyrics included), never written anywhere. Missing chart = video/audio only.
  Melody mel; bool haveMel = false;
  // The newest variant present wins (melody_7 .. melody_4, then plain "melody"): the variants carry the same notes, but "melody" is Latin-1 with the
  // Polish letters outside it already folded to ASCII while melody_4+ is UTF-8 with them (checked on SINGSTAR_80S).
  for (const char* v : {"melody_7", "melody_6", "melody_5", "melody_4", "melody"}) {
    if (!id || haveMel) break;
    auto e = (*m)->eeEntry(std::string("export\\") + id + "\\" + v);
    if (!e || e->size() > (4u << 20)) continue;
    std::string xml(e->size(), '\0');
    if (auto r = e->readAt(0, xml.data(), xml.size()); r && *r == xml.size()) if (auto pm = parseMelody(xml)) { mel = std::move(*pm); haveMel = true; }
  }
  if (!haveMel) std::fputs("note chart not available: no HUD, no scoring\n", stderr);
  if (nPl < 1 || nPl > 2) { std::fputs("--players must be 1 or 2\n", stderr); return 2; }
  if (player < 1 || player > 2) { std::fputs("--player must be 1 or 2\n", stderr); return 2; }
  // One entry per singer. Two players = duet: player 1 sings "Solo 1" sentences, player 2 "Solo 2"; "Group" sentences count for both.
  struct Pl { int ch = 0; std::string singer; double gate = 0.005; Scorer sc; std::vector<float> ring; PitchEstimate pitch; double phase = 0; };
  std::vector<Pl> pls;
  for (int i = 0; i < nPl; i++) pls.push_back(Pl{0, nPl == 2 ? (i == 0 ? "Solo 1" : "Solo 2") : singer, 0.005, Scorer(mel, diff, nPl == 2 ? (i == 0 ? "Solo 1" : "Solo 2") : singer), {}, {}, 0});
  struct Span { uint32_t a, b; }; std::vector<Span> sentSpan;
  // Per-tick note info for the hit effects (kind and octave-folded lane), and the effects themselves (kept in RAM, scroll with the song).
  std::vector<uint8_t> kindAt(mel.totalTicks, 0), laneAt(mel.totalTicks, 0);
  for (auto& sn : mel.sentences) for (auto& nt : sn.notes) for (uint32_t t = nt.startTick; t < nt.startTick + nt.durTick && t < mel.totalTicks; t++) {
    kindAt[t] = uint8_t(nt.kind); laneAt[t] = uint8_t(nt.kind == NoteKind::Rap || nt.kind == NoteKind::Freestyle ? 6 : nt.midi % 12); }
  struct Fx { int pi; uint32_t tick; int lane; double born; int big; };   // star burst anchored at a song tick on a lane; big = sentence "perfect" burst
  std::vector<Fx> fx; int64_t fxTick = -1; std::vector<size_t> sentDone(2, 0);
  for (auto& sn : mel.sentences) { if (sn.notes.empty()) { sentSpan.push_back({0, 0}); continue; } sentSpan.push_back({sn.notes.front().startTick, sn.notes.back().startTick + sn.notes.back().durTick}); }

  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) { std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError()); return 1; }
  std::printf("video driver: %s, audio driver: %s\n", SDL_GetCurrentVideoDriver(), SDL_GetCurrentAudioDriver());
  SDL_Window* win = SDL_CreateWindow("karaoke", 1280, 720, SDL_WINDOW_RESIZABLE);
  SDL_Renderer* ren = win ? SDL_CreateRenderer(win, nullptr) : nullptr;
  if (!ren) { std::fprintf(stderr, "window/renderer: %s\n", SDL_GetError()); return 1; }
  SDL_SetRenderVSync(ren, 1);
  HudArt art; const bool haveArt = ren && art.load(ren, **m);
  if (!haveArt) std::fputs("HUD artwork not available, using plain shapes\n", stderr);
  GFont fBig, fSmall; const bool gameFonts = ren && fBig.load(ren, **m, "helv_bold_36pt_ordered") && fSmall.load(ren, **m, "helv_bold_21pt_ordered");
  if (!gameFonts) std::fputs("game fonts not available, using the SDL debug font\n", stderr);
  SDL_Texture* tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_IYUV, SDL_TEXTUREACCESS_STREAMING, (*vid)->width(), (*vid)->height());
  // Microphone: native channel count (no downmix); the chosen channel is the singer. Analysed in RAM only.
  SDL_AudioStream* mic = nullptr; int micCh = 1, micRate = rate;
  if (micName && haveMel) {
    int nd = 0; SDL_AudioDeviceID* ids = SDL_GetAudioRecordingDevices(&nd); SDL_AudioDeviceID pick = 0;
    for (int i = 0; i < nd && !pick; i++) { const char* n = SDL_GetAudioDeviceName(ids[i]); if (n && std::strstr(n, micName)) pick = ids[i]; }
    std::string pickedName; if (pick) pickedName = SDL_GetAudioDeviceName(pick);
    SDL_free(ids);
    if (!pick) { std::fprintf(stderr, "no capture device matching \"%s\"\n", micName); return 1; }
    SDL_AudioSpec nat{}; SDL_GetAudioDeviceFormat(pick, &nat, nullptr);
    micCh = std::clamp(nat.channels, 1, 8); micRate = nat.freq > 0 ? nat.freq : rate;
    if (nPl == 2 && micCh < 2) { std::fputs("two players need a capture device with at least 2 channels\n", stderr); return 1; }
    // calibration.ini (settings only) applies when it was measured on this very device and channel count
    std::optional<Calibration> cal;
    { const char* xc = std::getenv("XDG_CONFIG_HOME"); const char* hm = std::getenv("HOME");
      std::string path = (xc && *xc ? std::string(xc) : (hm ? std::string(hm) + "/.config" : std::string("."))) + "/karaoke/calibration.ini";
      std::ifstream f(path); std::stringstream ss; ss << f.rdbuf();
      if (auto c = parseCalibration(ss.str()); c && c->device == pickedName && c->channels == micCh) { cal = *c; std::printf("calibration: %s\n", path.c_str()); if (!offsetGiven && c->latencyMs) micOffsetMs = *c->latencyMs; } }
    for (int i = 0; i < nPl; i++) {
      int ch = i == 0 ? micChannel : micChannel2, calIdx = nPl == 2 ? i : player - 1;
      if (ch < 0 && cal && cal->player[calIdx] >= 0) ch = cal->player[calIdx];
      if (ch < 0) ch = nPl == 2 ? i : 0;
      if (ch >= micCh) { std::fprintf(stderr, "mic channel %d not in 0..%d\n", ch, micCh - 1); return 1; }
      pls[i].ch = ch; if (cal && size_t(ch) < cal->gate.size()) pls[i].gate = cal->gate[ch];
      std::printf("player %d (%s) -> capture ch%d, gate %.4f\n", i + 1, pls[i].singer.empty() ? "all" : pls[i].singer.c_str(), ch, pls[i].gate);
    }
    if (nPl == 2 && pls[0].ch == pls[1].ch) { std::fputs("both players map to the same capture channel\n", stderr); return 1; }
    std::printf("mic offset %.0f ms\n", micOffsetMs);
    SDL_AudioSpec ms{SDL_AUDIO_F32, micCh, micRate};
    mic = SDL_OpenAudioDeviceStream(pick, &ms, nullptr, nullptr);
    if (!mic) { std::fprintf(stderr, "mic open: %s\n", SDL_GetError()); return 1; }
    SDL_ResumeAudioStreamDevice(mic);
  }
  constexpr size_t kYinWin = 2048;   // 43 ms at 48 kHz: >= 2 periods of 80 Hz, shorter than one tick (86 ms at 87 BPM)
  const bool scoring = haveMel && (mic || synth);
  std::vector<float> micBuf(8192 * 8); double lastWall = 0;
  if (synth && nPl == 2) { pls[0].ch = 0; pls[1].ch = 1; }
  int64_t lastTick = -1; Clock::time_point wall0 = Clock::now();
  SDL_AudioSpec spec{SDL_AUDIO_S16, 2, rate};
  SDL_AudioStream* as = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
  if (!tex || !as) { std::fprintf(stderr, "texture/audio: %s\n", SDL_GetError()); return 1; }

  // Audio feeder: bounded queue (<= ~1.5 s ahead). It is the only reader of the .mib.
#ifdef KC_DEV_CAPTURE
  FILE* devAudio = (devDir && audioSecs > 0) ? std::fopen((std::string(devDir) + "/audio_s16le_stereo_48k.raw").c_str(), "wb") : nullptr;
  uint64_t devAudioFrames = 0;
#endif
  std::atomic<uint64_t> put{0}; std::atomic<bool> stop{false}, audioEnd{false};
  std::thread feeder([&] {
    MibStream ms((*m)->mib(), *mih); std::vector<std::vector<int16_t>> blk; std::vector<int16_t> st;
    while (!stop) {
      if (SDL_GetAudioStreamQueued(as) > int(rate * 4 * 3 / 2)) { std::this_thread::sleep_for(std::chrono::milliseconds(20)); continue; }
      auto r = ms.readBlock(blk);
      if (!r || !*r) break;
      st.resize(blk[0].size() * 2);
      for (size_t i = 0; i < blk[0].size(); i++) { st[2 * i] = blk[0][i]; st[2 * i + 1] = blk[1][i]; }
#ifdef KC_DEV_CAPTURE
      if (devAudio && devAudioFrames < uint64_t(audioSecs * rate)) { std::fwrite(st.data(), 4, st.size() / 2, devAudio); devAudioFrames += st.size() / 2; }
#endif
      SDL_PutAudioStreamData(as, st.data(), int(st.size() * 2));
      put += blk[0].size();
    }
    audioEnd = true;
  });
  // wait for the first block so the clock starts with data queued
  while (put == 0 && !audioEnd) std::this_thread::sleep_for(std::chrono::milliseconds(5));
  SDL_ResumeAudioStreamDevice(as);

  uint32_t shown = 0, skipped = 0, lastFrame = UINT32_MAX, underruns = 0, decodeFail = 0; double lateSum = 0, lateMax = 0; bool paused = false, quit = false, ended = false, quitByUser = false;
  auto start = Clock::now();
  while (!quit) {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
      if (ev.type == SDL_EVENT_QUIT) { quit = true; quitByUser = true; }
      if (ev.type == SDL_EVENT_KEY_DOWN) {
        if (ev.key.key == SDLK_ESCAPE || ev.key.key == SDLK_Q) { quit = true; quitByUser = true; }
        if (ev.key.key == SDLK_SPACE) { paused = !paused; paused ? SDL_PauseAudioStreamDevice(as) : SDL_ResumeAudioStreamDevice(as); }
      }
    }
    // clock = samples handed to SDL minus samples still queued in the stream (device buffer latency not measured)
    int64_t queued = SDL_GetAudioStreamQueued(as) / 4;
    double clock = double(int64_t(put.load()) - queued) / rate;
    if (!paused && queued == 0 && !audioEnd) underruns++;
    if (audioEnd && queued == 0) { ended = true; break; }
    if (autoQuit > 0 && clock >= autoQuit) break;
    if (scoring && !paused) {
      const double songT = clock - chartOffsetMs / 1000.0, tickF = songT / mel.tickSec;
      const int64_t curTick = tickF < 0 ? -1 : int64_t(tickF);
      double wallNow = std::chrono::duration<double>(Clock::now() - wall0).count();
      if (mic) {
        for (int got; (got = SDL_GetAudioStreamData(mic, micBuf.data(), int(micBuf.size() * sizeof(float)))) > 0;) {
          size_t frames = size_t(got) / sizeof(float) / micCh;
          for (auto& pl : pls) for (size_t f = 0; f < frames; f++) pl.ring.push_back(micBuf[f * micCh + pl.ch]);
        }
      } else {   // synthetic singers: each sings its own sentences at the chart's pitch, through the same YIN + scorer path
        size_t n = size_t(std::clamp((wallNow - lastWall) * micRate, 0.0, 0.25 * micRate));
        for (int pi = 0; pi < nPl; pi++) {
          auto& pl = pls[pi]; double hz = 0;
          if (curTick >= 0 && synthMute != pi + 1) for (auto& sn : mel.sentences) {
            if (!pl.singer.empty() && !sn.singer.empty() && sn.singer != pl.singer && sn.singer != "Group") continue;
            for (auto& nt : sn.notes)
              if (uint32_t(curTick) >= nt.startTick && uint32_t(curTick) < nt.startTick + nt.durTick && nt.kind != NoteKind::Rest && nt.kind != NoteKind::Freestyle) hz = 440.0 * std::pow(2.0, (nt.midi + (nt.midi < 50 ? 12 : 0) - 69) / 12.0);
          }
          for (size_t i = 0; i < n; i++) { pl.phase += 2 * M_PI * hz / micRate; if (pl.phase > 2 * M_PI) pl.phase -= 2 * M_PI; pl.ring.push_back(hz > 0 ? 0.3f * float(std::sin(pl.phase)) : 0.f); }
        }
      }
      lastWall = wallNow;
      for (auto& pl : pls) if (pl.ring.size() > kYinWin) pl.ring.erase(pl.ring.begin(), pl.ring.end() - kYinWin);
      if (curTick > lastTick) {
        // the analysis window just closed covers the end of the previous tick, so pitch is attributed to tick t-1
        const double lat = micOffsetMs / 1000.0 / mel.tickSec;   // pitch heard now belongs to song time `micOffset` earlier
        for (auto& pl : pls) {
          pl.pitch = pl.ring.size() >= kYinWin ? yinEstimate(pl.ring, micRate, 80, 1000, 0.15, pl.gate) : PitchEstimate{};
          for (int64_t t = std::max<int64_t>(lastTick + 1, curTick - 64); t <= curTick; t++) { int64_t at = t - 1 - int64_t(lat); if (at >= 0) pl.sc.addTick(uint32_t(at), pl.pitch.voiced, pl.pitch.midi); }
        }
        lastTick = curTick;
        // effects: a golden note's first scored tick bursts a star; a finished sentence sung >= 85% right bursts a bigger one at its end
        for (int64_t t = std::max<int64_t>(fxTick + 1, 0); t <= curTick - 2 && t < int64_t(mel.totalTicks); t++) {
          for (int pi = 0; pi < nPl; pi++) if (kindAt[size_t(t)] == uint8_t(NoteKind::Golden) && pls[pi].sc.hit(uint32_t(t)) && (t == 0 || !pls[pi].sc.hit(uint32_t(t - 1)) || kindAt[size_t(t - 1)] != uint8_t(NoteKind::Golden)))
            fx.push_back({pi, uint32_t(t), laneAt[size_t(t)], clock, 0});
          fxTick = t;
        }
        for (int pi = 0; pi < nPl; pi++) while (sentDone[size_t(pi)] < mel.sentences.size()) {
          const size_t si = sentDone[size_t(pi)]; const auto& sp = sentSpan[si]; if (sp.b <= sp.a) { sentDone[size_t(pi)]++; continue; }
          if (int64_t(sp.b) + 2 > curTick) break;
          const auto& sn = mel.sentences[si]; sentDone[size_t(pi)]++;
          if (!(pls[pi].singer.empty() || sn.singer.empty() || sn.singer == pls[pi].singer || sn.singer == "Group")) continue;
          uint32_t total = 0, hits = 0; for (uint32_t t = sp.a; t < sp.b && t < mel.totalTicks; t++) { const auto k = kindAt[t]; if (k == uint8_t(NoteKind::Normal) || k == uint8_t(NoteKind::Golden) || k == uint8_t(NoteKind::Rap)) { total++; hits += pls[pi].sc.hit(t); } }
          if (total >= 4 && hits * 100 >= total * 85) fx.push_back({pi, sp.b, laneAt[sp.b - 1], clock, 1});
        }
      }
    }
    uint32_t target = clock < 0 ? 0 : uint32_t(clock * IpuVideo::fps());
    if (target >= (*vid)->frames()) target = (*vid)->frames() - 1;
    if (target != lastFrame) {
      auto f = (*vid)->decode(target);
      if (f) {
        SDL_UpdateYUVTexture(tex, nullptr, f->plane[0], f->stride[0], f->plane[1], f->stride[1], f->plane[2], f->stride[2]);
        if (lastFrame != UINT32_MAX && target > lastFrame + 1) skipped += target - lastFrame - 1;
        double late = clock - target / IpuVideo::fps(); lateSum += late; lateMax = std::max(lateMax, late); shown++;
      } else decodeFail++;
      lastFrame = target;
    }
    int ww, wh; SDL_GetWindowSize(win, &ww, &wh);
    float sc = std::min(float(ww) / (*vid)->width(), float(wh) / (*vid)->height());
    SDL_FRect dst{(ww - (*vid)->width() * sc) / 2, (wh - (*vid)->height() * sc) / 2, (*vid)->width() * sc, (*vid)->height() * sc};
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255); SDL_RenderClear(ren);
    SDL_RenderTexture(ren, tex, nullptr, &dst);
    if (haveMel) {   // HUD: pitch lanes (12 pitch classes, octave folded), lyric line, score
      const double songT = clock - chartOffsetMs / 1000.0, tickNow = songT / mel.tickSec;
      const float L = 0, T = wh * 0.50f, Hh = wh * 0.32f, rh = Hh / 12, nowX = ww * 0.25f; const double past = 2.0, fut = 6.0;
      auto xOf = [&](double tick) { return float(nowX + (tick - tickNow) * mel.tickSec / (past + fut) * ww); };
      SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
      SDL_SetRenderDrawColor(ren, 0, 0, 0, 150); SDL_FRect bg{L, T, float(ww), Hh}; SDL_RenderFillRect(ren, &bg);
      const std::array<Uint8, 3> pCol[2] = {haveArt ? art.colour("NoteP1Bar", {0, 187, 240}) : std::array<Uint8, 3>{60, 190, 255}, haveArt ? art.colour("NoteP2Bar", {236, 22, 47}) : std::array<Uint8, 3>{255, 90, 200}};
      const auto gold = haveArt ? art.colour("NoteTargetBar", {255, 215, 27}) : std::array<Uint8, 3>{255, 215, 27};
      const auto grey = haveArt ? art.colour("NoteTargetOutline", {120, 120, 120}) : std::array<Uint8, 3>{120, 120, 120};
      const float noteH = rh * 1.9f, barH = noteH * 0.62f;   // outline height, filled-bar height inside it
      auto laneY = [&](int pc) { return T + Hh - (pc + 0.5f) * rh; };
      auto owns = [&](const Pl& pl, const MelodySentence& sn) { return pl.singer.empty() || sn.singer.empty() || sn.singer == pl.singer || sn.singer == "Group"; };
      for (auto& sn : mel.sentences) {
        const bool mine = nPl == 2 || singer.empty() || sn.singer == singer || sn.singer == "Group";
        for (auto& nt : sn.notes) {
          if (nt.kind == NoteKind::Rest) continue;
          float x0 = xOf(nt.startTick), x1 = xOf(nt.startTick + nt.durTick);
          if (x1 < 0 || x0 > ww) continue;
          int pc = nt.kind == NoteKind::Rap || nt.kind == NoteKind::Freestyle ? 6 : nt.midi % 12; const float cy = laneY(pc);
          const Uint8 a = mine ? 235 : 80; const bool goldN = nt.kind == NoteKind::Golden;
          if (haveArt) {
            // reference note: outline (grey; gold for golden notes); freestyle drawn thin and pale
            if (nt.kind == NoteKind::Freestyle) art.slice3("noteThinOutline_medium", x0, std::max(x1 - 1, x0 + 6), cy, noteH, {170, 170, 170}, a);
            else art.slice3("noteOutline_medium", x0, std::max(x1 - 1, x0 + 8), cy, noteH, goldN ? gold : (nt.kind == NoteKind::Rap ? std::array<Uint8, 3>{255, 140, 40} : grey), a);
            // the part sung correctly fills the note in the singer's colour, with a highlight along its top
            if (scoring && nt.kind != NoteKind::Freestyle) for (int pi = 0; pi < nPl; pi++) {
              if (!owns(pls[pi], sn)) continue;
              uint32_t t = nt.startTick; const uint32_t te = nt.startTick + nt.durTick;
              while (t < te) {
                if (!pls[pi].sc.hit(t)) { t++; continue; }
                uint32_t u = t; while (u < te && pls[pi].sc.hit(u)) u++;
                const float fx0 = xOf(t) + noteH * 0.12f, fx1 = std::max(xOf(u) - noteH * 0.12f, fx0 + 4);
                art.slice3("noteBar_medium", fx0, fx1, cy, barH, pCol[pi], 255);
                art.slice3("noteHighlight_medium", fx0, fx1, cy - barH * 0.22f, barH * 0.42f, {255, 255, 255}, 150);
                t = u;
              }
            }
            if (goldN) art.sprite("bonus_star", x1 + noteH * 0.15f, cy - noteH * 0.55f, noteH * 0.95f, gold, a);
          } else {
            Uint8 cr = 60, cg = 190, cb = 255; if (nPl == 2) { if (sn.singer == "Solo 2") { cr = 255; cg = 90; cb = 200; } else if (sn.singer != "Solo 1") { cr = 210; cg = 210; cb = 255; } }
            SDL_FRect r{x0, cy - rh / 2 + 2, std::max(2.f, x1 - x0 - 1), rh - 4};
            if (goldN) SDL_SetRenderDrawColor(ren, 255, 215, 0, a); else if (nt.kind == NoteKind::Rap) SDL_SetRenderDrawColor(ren, 255, 140, 40, a);
            else if (nt.kind == NoteKind::Freestyle) SDL_SetRenderDrawColor(ren, 150, 150, 150, a); else SDL_SetRenderDrawColor(ren, cr, cg, cb, a);
            SDL_RenderFillRect(ren, &r);
          }
        } }
      SDL_SetRenderDrawColor(ren, 255, 255, 255, 220); SDL_RenderLine(ren, nowX, T, nowX, T + Hh);
      // star bursts: textures\\anims\\star0..8 (the game's StarAnim: 9 frames, repeat, nearest filter), played once at 14 fps, rising slowly
      if (haveArt) {
        for (size_t i = 0; i < fx.size();) {
          const double age = clock - fx[i].born; const int frame = int(age * 14.0);
          if (frame >= 9) { fx.erase(fx.begin() + long(i)); continue; }
          const auto& f = fx[i]; const float x = xOf(f.tick), y = laneY(f.lane) - float(age) * noteH * 0.8f - noteH * 0.4f, sz = noteH * (f.big ? 2.6f : 1.5f);
          if (x > -sz && x < ww + sz) art.animFrame("star" + std::to_string(frame), x, y, sz, {255, 255, 255}, 255);
          i++;
        }
      }
      // the voice: a short bar at the sung pitch on the "now" line; it glows (and sparkles) while the sung tick is being scored as a hit
      if (scoring) for (int pi = 0; pi < nPl; pi++) if (pls[pi].pitch.voiced) {
        int pc = int(std::lround(pls[pi].pitch.midi)) % 12; if (pc < 0) pc += 12;
        const float cy = laneY(pc), len = noteH * 1.6f, px = nowX + pi * 4.f; const bool hitting = tickNow >= 1 && pls[pi].sc.hit(uint32_t(tickNow) - 1);
        if (haveArt) {
          if (hitting) { art.sprite("glow_small2", px, cy, noteH * 3.2f, pCol[pi], 150);
            for (int k = 0; k < 3; k++) { const double ph = clock * 3.0 + k * 2.1 + pi; const float dx = float(std::fmod(ph, 1.0)) * noteH * 2.0f, dy = float(std::sin(ph * 6.0 + k)) * noteH * 0.7f;
              art.sprite("star2", px - dx, cy + dy, noteH * 0.5f, {255, 255, 255}, Uint8(255 * (1.0 - std::fmod(ph, 1.0))), clock * 180.0 + k * 40); } }
          art.slice3("noteBar_small", px - len / 2, px + len / 2, cy, noteH * 0.5f, pCol[pi], 255);
          art.slice3("noteHighlight_small", px - len / 2, px + len / 2, cy - noteH * 0.1f, noteH * 0.2f, {255, 255, 255}, 170);
        } else { SDL_SetRenderDrawColor(ren, pCol[pi][0], pCol[pi][1], pCol[pi][2], 255); SDL_FRect r{nowX - 6 + pi * 14, cy - 6, 12, 12}; SDL_RenderFillRect(ren, &r); }
      }
      // current + next sentence lyrics; sung part (notes already started) highlighted
      int cur = -1; for (size_t i = 0; i < sentSpan.size(); i++) if (sentSpan[i].b > sentSpan[i].a && tickNow < sentSpan[i].b) { cur = int(i); break; }
      for (int k = 0; k < 2 && cur >= 0 && size_t(cur + k) < mel.sentences.size(); k++) {
        std::string full, sung; for (auto& nt : mel.sentences[cur + k].notes) { full += lyricText(nt.lyric); if (k == 0 && tickNow >= nt.startTick && nt.kind != NoteKind::Rest) sung = full; }
        const bool p2 = nPl == 2 && mel.sentences[cur].singer == "Solo 2";
        if (gameFonts) {
          const GFont& gf = k ? fSmall : fBig; float sc = wh * (k ? 0.045f : 0.07f) / gf.f->lineHeight();
          if (gf.width(full, sc) > ww * 0.96f) sc *= ww * 0.96f / gf.width(full, sc);
          float x = (ww - gf.width(full, sc)) / 2, y = T + Hh + 8 + (k ? wh * 0.075f : 0);
          gf.draw(ren, full, x + 2, y + 2, sc, 0, 0, 0); gf.draw(ren, full, x, y, sc, 255, 255, 255);
          if (!sung.empty()) { if (p2) gf.draw(ren, sung, x, y, sc, 255, 140, 230); else gf.draw(ren, sung, x, y, sc, 255, 220, 40); }
        } else {
          SDL_SetRenderScale(ren, k ? 2.f : 3.f, k ? 2.f : 3.f); const float z = k ? 2.f : 3.f;
          float y = (T + Hh + 12 + k * 34) / z, x = std::max(2.f, (ww / z - full.size() * 8) / 2);
          SDL_SetRenderDrawColor(ren, 255, 255, 255, 255); SDL_RenderDebugText(ren, x, y, full.c_str());
          if (!sung.empty()) { if (p2) SDL_SetRenderDrawColor(ren, 255, 140, 230, 255); else SDL_SetRenderDrawColor(ren, 255, 220, 40, 255); SDL_RenderDebugText(ren, x, y, sung.c_str()); }
          SDL_SetRenderScale(ren, 1, 1);
        }
      }
      for (int pi = 0; pi < nPl; pi++) {
        char sb[64]; if (scoring) std::snprintf(sb, sizeof sb, nPl == 2 ? "P%d %u" : "%u", pi + 1, pls[pi].sc.score()); else std::snprintf(sb, sizeof sb, "no input");
        Uint8 cr = 255, cg = 255, cb = 255; if (nPl == 2) { cr = pi == 0 ? 60 : 255; cg = pi == 0 ? 190 : 90; cb = pi == 0 ? 255 : 200; }
        if (haveArt && scoring) {   // score bar: fill = score / 10000, in the game's total-score colour for the player
          const float bw = ww * 0.34f, bx = nPl == 2 && pi == 1 ? ww - bw - 10.f : 10.f, bh = wh * 0.075f;
          art.scoreBar(bx, bx + bw, 6, bh, pls[pi].sc.score() / 10000.0, art.colour(pi == 0 ? "Player1TotalScore" : "Player2TotalScore", {112, 191, 225}));
          if (pls[pi].pitch.voiced) art.animFrame("bars" + std::to_string(int(clock * 8.0) % 8), pi == 1 && nPl == 2 ? bx - bh * 0.5f : bx + bw + bh * 0.5f, 6 + bh / 2, bh * 1.2f, {255, 255, 255}, 255);   // voice-activity bars (anims\\bars0..7, 8 fps)
          if (gameFonts) { const float sc = bh * 0.55f / fBig.f->lineHeight(), w = fBig.width(sb, sc); fBig.draw(ren, sb, bx + bw - w - bh * 0.4f + 1, 6 + bh * 0.22f + 1, sc, 0, 0, 0); fBig.draw(ren, sb, bx + bw - w - bh * 0.4f, 6 + bh * 0.22f, sc, 255, 255, 255); }
        } else if (gameFonts) {
          const float sc = wh * 0.06f / fBig.f->lineHeight(), w = fBig.width(sb, sc), x = pi == 0 ? 12.f : ww - w - 12.f;
          fBig.draw(ren, sb, x + 2, 10, sc, 0, 0, 0); fBig.draw(ren, sb, x, 8, sc, cr, cg, cb);
        } else {
          SDL_SetRenderScale(ren, 3, 3); SDL_SetRenderDrawColor(ren, cr, cg, cb, 255);
          SDL_RenderDebugText(ren, pi == 0 ? 8 / 3.f : std::max(2.f, ww / 3.f - std::strlen(sb) * 8 - 8 / 3.f), 8 / 3.f, sb); SDL_SetRenderScale(ren, 1, 1);
        }
      }
      SDL_SetRenderScale(ren, 1, 1);
    }
#ifdef KC_DEV_CAPTURE
    if (devDir && shotAt >= 0 && clock >= shotAt) {
      if (SDL_Surface* sf = SDL_RenderReadPixels(ren, nullptr)) { SDL_SaveBMP(sf, (std::string(devDir) + "/shot.bmp").c_str()); SDL_DestroySurface(sf); }
      shotAt = -1;
    }
#endif
    SDL_RenderPresent(ren);
  }
  double wall = std::chrono::duration<double>(Clock::now() - start).count();
  stop = true; feeder.join();
#ifdef KC_DEV_CAPTURE
  if (devAudio) std::fclose(devAudio);
#endif
  if (scoring) for (int pi = 0; pi < nPl; pi++) std::printf("player %d score %u / 10000 (%u of %u offered points, full part %u), tolerance %.1f semitones, mic offset %.0f ms, chart offset %.0f ms\n", pi + 1, pls[pi].sc.score(), pls[pi].sc.points(), pls[pi].sc.offered(), pls[pi].sc.maxPoints(), ScoreTolerance::semitones(diff), micOffsetMs, chartOffsetMs);
  std::printf("wall %.1fs, frames shown %u, skipped %u, decode failures %u, audio underruns(polls) %u, lateness avg %.1f ms max %.1f ms\n", wall, shown, skipped, decodeFail, underruns,
              shown ? lateSum / shown * 1000 : 0, lateMax * 1000);
  if (scoring && (ended || showResults) && !quitByUser) {   // results screen in the same window (logical 640x512), until a key or --results-seconds
    ResultsData rd; rd.players = nPl; rd.song = label;
    for (int pi = 0; pi < nPl; pi++) { auto& P = rd.p[pi]; const auto& sc = pls[pi].sc; P.notes = sc.pointsOf(NoteKind::Normal); P.golden = sc.pointsOf(NoteKind::Golden); P.rap = sc.pointsOf(NoteKind::Rap); P.maxPoints = sc.maxPoints(); P.score = sc.score(); }
    std::string err; auto rs = ResultsScreen::create(**m, ren, "polish", rd, &err);
    if (!rs) std::fprintf(stderr, "results: %s\n", err.c_str());
    else {
      SDL_SetRenderLogicalPresentation(ren, ResultsScreen::kW, ResultsScreen::kH, SDL_LOGICAL_PRESENTATION_LETTERBOX); SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
      auto t0 = Clock::now(), last = t0; bool done = false;
      while (!done) {
        SDL_Event ev; while (SDL_PollEvent(&ev)) { if (ev.type == SDL_EVENT_QUIT) done = true; if (ev.type == SDL_EVENT_KEY_DOWN && (ev.key.key == SDLK_ESCAPE || ev.key.key == SDLK_RETURN || ev.key.key == SDLK_SPACE || ev.key.key == SDLK_Q)) done = true; }
        const auto now = Clock::now(); rs->advance(std::chrono::duration<double>(now - last).count()); last = now; rs->draw();
#ifdef KC_DEV_CAPTURE
        if (devDir && shotAt >= 0 && showResults && rs->time() >= 2.5) { if (SDL_Surface* sf = SDL_RenderReadPixels(ren, nullptr)) { SDL_SaveBMP(sf, (std::string(devDir) + "/shot.bmp").c_str()); SDL_DestroySurface(sf); } shotAt = -1; }
#endif
        SDL_RenderPresent(ren); if (resultsSecs > 0 && rs->time() >= resultsSecs) done = true; SDL_Delay(5);
      }
    }
  }
  if (mic) SDL_DestroyAudioStream(mic);
  SDL_DestroyAudioStream(as); SDL_DestroyTexture(tex); SDL_DestroyRenderer(ren); SDL_DestroyWindow(win); SDL_Quit();
  return decodeFail ? 1 : 0;
}
