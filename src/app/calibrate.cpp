// Microphone calibration. Steps: silence (noise floor -> pitch gate), player1 / player2 (which capture channel is whose),
// latency (output click -> mic, only with a real playback device). Captured audio is analysed in RAM and discarded;
// only the numbers in calibration.ini are stored.
#include "audio/calibration.hpp"
#include "audio/pitch_yin.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
using namespace kc;
static double db(double v) { return v > 1e-9 ? 20 * std::log10(v) : -180; }
static std::string configPath() {
  const char* x = std::getenv("XDG_CONFIG_HOME"); const char* h = std::getenv("HOME");
  std::string base = x && *x ? x : (h ? std::string(h) + "/.config" : ".");
  return base + "/karaoke/calibration.ini";
}
struct Capture {
  SDL_AudioStream* st = nullptr; int ch = 1, sr = 48000;
  // Records `secs` seconds, interleaved float, with the SDL tick (ns) at which each chunk was polled.
  std::vector<float> run(double secs, std::vector<std::pair<size_t, Uint64>>* marks = nullptr) {
    std::vector<float> all, buf(4096 * ch); SDL_ClearAudioStream(st); Uint64 t0 = SDL_GetTicks();
    while (SDL_GetTicks() - t0 < secs * 1000) {
      int got = SDL_GetAudioStreamData(st, buf.data(), int(buf.size() * sizeof(float)));
      if (got <= 0) { SDL_Delay(2); continue; }
      all.insert(all.end(), buf.begin(), buf.begin() + got / sizeof(float));
      if (marks) marks->push_back({all.size() / ch, SDL_GetTicksNS()});
    }
    return all;
  }
};
static std::vector<double> chRms(const std::vector<float>& a, int ch, size_t skipFrames = 0) {
  std::vector<double> s(ch, 0); size_t n = a.size() / ch; if (n <= skipFrames) return s;
  for (size_t f = skipFrames; f < n; f++) for (int c = 0; c < ch; c++) s[c] += double(a[f * ch + c]) * a[f * ch + c];
  for (auto& v : s) v = std::sqrt(v / (n - skipFrames));
  return s;
}
static void countdown(const char* what) {
  std::printf("%s\n", what); for (int i = 3; i >= 1; i--) { std::printf("  starting in %d...\n", i); std::fflush(stdout); SDL_Delay(1000); }
}
int main(int argc, char** argv) {
  const char* devName = nullptr; std::string step = "all"; bool save = true;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--device" && i + 1 < argc) devName = argv[++i];
    else if (a == "--step" && i + 1 < argc) step = argv[++i];
    else if (a == "--no-save") save = false;
    else { std::fprintf(stderr, "usage: karaoke-calibrate --device <capture name substring> [--step all|silence|player1|player2|latency] [--no-save]\n"); return 2; }
  }
  if (!devName) { std::fprintf(stderr, "--device required (see karaoke-mic --list-audio-devices)\n"); return 2; }
  if (!SDL_Init(SDL_INIT_AUDIO)) { std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError()); return 1; }
  int n = 0; SDL_AudioDeviceID* ids = SDL_GetAudioRecordingDevices(&n); SDL_AudioDeviceID pick = 0; std::string pickName;
  for (int i = 0; i < n && !pick; i++) { const char* nm = SDL_GetAudioDeviceName(ids[i]); if (nm && std::strstr(nm, devName)) { pick = ids[i]; pickName = nm; } }
  SDL_free(ids);
  if (!pick) { std::fprintf(stderr, "no capture device matching \"%s\"\n", devName); return 1; }
  SDL_AudioSpec nat{}; SDL_GetAudioDeviceFormat(pick, &nat, nullptr);
  Capture cap; cap.ch = std::clamp(nat.channels, 1, 8); cap.sr = nat.freq > 0 ? nat.freq : 48000;
  SDL_AudioSpec spec{SDL_AUDIO_F32, cap.ch, cap.sr}; cap.st = SDL_OpenAudioDeviceStream(pick, &spec, nullptr, nullptr);
  if (!cap.st) { std::fprintf(stderr, "open: %s\n", SDL_GetError()); return 1; }
  SDL_ResumeAudioStreamDevice(cap.st);
  std::printf("device \"%s\": %d ch, %d Hz\n", pickName.c_str(), cap.ch, cap.sr);

  Calibration cal;   // start from the existing file so a single step can be redone
  { std::ifstream f(configPath()); std::stringstream ss; ss << f.rdbuf(); if (auto old = parseCalibration(ss.str()); old && old->device == pickName && old->channels == cap.ch) cal = *old; }
  cal.device = pickName; cal.channels = cap.ch; if (cal.gate.size() != size_t(cap.ch)) cal.gate.assign(cap.ch, 0.005);
  std::vector<double> noise(cap.ch, 0.004); bool changed = false, failed = false;
  SDL_Delay(300); cap.run(0.5);   // let the device settle

  if (step == "all" || step == "silence") {
    countdown("STEP silence: stay quiet and keep the microphones still for 4 s.");
    auto a = cap.run(4.0); noise = chRms(a, cap.ch, size_t(cap.sr / 2));
    for (int c = 0; c < cap.ch; c++) { cal.gate[c] = recommendGate(noise[c]); std::printf("  ch%d noise floor %.1f dBFS -> pitch gate %.4f (%.1f dBFS)\n", c, db(noise[c]), cal.gate[c], db(cal.gate[c])); }
    changed = true;
  } else for (int c = 0; c < cap.ch; c++) noise[c] = cal.gate[c] / 3;
  for (int pn = 1; pn <= 2; pn++) {
    if (step != "all" && step != (pn == 1 ? "player1" : "player2")) continue;
    if (cap.ch < 2) { std::printf("STEP player%d skipped: device has one channel\n", pn); continue; }
    char msg[160]; std::snprintf(msg, sizeof msg, "STEP player%d: sing or hum steadily into the %s microphone ONLY for 5 s.", pn, pn == 1 ? "first (red)" : "second (blue)");
    countdown(msg);
    auto a = cap.run(5.0); auto r = chRms(a, cap.ch, size_t(cap.sr / 4));
    for (int c = 0; c < cap.ch; c++) std::printf("  ch%d rms %.1f dBFS\n", c, db(r[c]));
    // sanity: the voice must be well above that channel's noise floor and be pitched, else the user did not sing
    auto pk = pickChannel(r);
    size_t n1 = a.size() / cap.ch; int voicedWin = 0, wins = 0;
    if (pk.channel >= 0) for (size_t s = cap.sr / 4; s + 2048 <= n1; s += 2048) { std::vector<float> w(2048); for (size_t i = 0; i < 2048; i++) w[i] = a[(s + i) * cap.ch + pk.channel]; wins++; if (yinEstimate(w, cap.sr, 80, 1000, 0.15, cal.gate[pk.channel]).voiced) voicedWin++; }
    if (pk.channel < 0 || r[pk.channel] < 4 * noise[pk.channel] || wins == 0 || voicedWin * 3 < wins) { std::printf("  FAIL: no clear pitched voice heard (voiced %d of %d windows). Not saved.\n", voicedWin, wins); failed = true; continue; }
    if (!pk.ok) { std::printf("  FAIL: ch%d only %.1f dB above the other channel (< 6 dB): ambiguous or crosstalk. Not saved.\n", pk.channel, pk.ratioDb); failed = true; continue; }
    if (cal.player[2 - pn] == pk.channel) { std::printf("  FAIL: ch%d is already assigned to player%d. Not saved.\n", pk.channel, 3 - pn); failed = true; continue; }
    cal.player[pn - 1] = pk.channel; changed = true;
    std::printf("  player%d = capture channel %d (%.1f dB above the other channel, voiced %d of %d windows)\n", pn, pk.channel, pk.ratioDb, voicedWin, wins);
  }
  if (step == "all" || step == "latency") {
    int no = 0; SDL_AudioDeviceID* outs = SDL_GetAudioPlaybackDevices(&no); std::string outName; SDL_AudioDeviceID out = 0;
    for (int i = 0; i < no; i++) { const char* nm = SDL_GetAudioDeviceName(outs[i]); if (nm && !std::strstr(nm, "Dummy")) { out = outs[i]; outName = nm; break; } }
    SDL_free(outs);
    if (!out) std::puts("STEP latency skipped: no real playback device (only a dummy sink). Nothing was measured, nothing saved.");
    else {
      std::printf("STEP latency: playing clicks on \"%s\"; the microphone must hear the speaker (turn it up, keep the mic near it).\n", outName.c_str());
      SDL_AudioSpec os{SDL_AUDIO_F32, 1, cap.sr}; SDL_AudioStream* ost = SDL_OpenAudioDeviceStream(out, &os, nullptr, nullptr);
      if (!ost) { std::printf("  FAIL: cannot open playback: %s\n", SDL_GetError()); failed = true; }
      else {
        SDL_ResumeAudioStreamDevice(ost); std::vector<double> delays; std::vector<float> click(size_t(cap.sr * 0.005));
        for (size_t i = 0; i < click.size(); i++) click[i] = 0.8f * float(std::sin(2 * M_PI * 1000 * i / cap.sr));
        const int mc = cal.player[0] >= 0 ? cal.player[0] : 0; std::vector<float> all, buf(4096 * cap.ch); std::vector<std::pair<size_t, Uint64>> marks; std::vector<Uint64> pushT;
        SDL_ClearAudioStream(cap.st); Uint64 t0 = SDL_GetTicks(); size_t sent = 0;
        while (SDL_GetTicks() - t0 < 6500) {
          if (sent < 5 && SDL_GetTicks() - t0 >= 800 + 1000 * sent && SDL_GetAudioStreamQueued(ost) == 0) { pushT.push_back(SDL_GetTicksNS()); SDL_PutAudioStreamData(ost, click.data(), int(click.size() * sizeof(float))); sent++; }
          int got = SDL_GetAudioStreamData(cap.st, buf.data(), int(buf.size() * sizeof(float)));
          if (got <= 0) { SDL_Delay(1); continue; }
          all.insert(all.end(), buf.begin(), buf.begin() + got / sizeof(float)); marks.push_back({all.size() / cap.ch, SDL_GetTicksNS()});
        }
        std::vector<float> mono(all.size() / cap.ch); for (size_t i = 0; i < mono.size(); i++) mono[i] = all[i * cap.ch + mc];
        auto arrival = [&](size_t i) { for (auto& m : marks) if (m.first > i) return double(m.second) - double(m.first - i) / cap.sr * 1e9; return -1.0; };
        for (Uint64 pt : pushT) {
          size_t from = 0; for (auto& m : marks) if (m.second <= pt) from = m.first;
          auto on = findOnset(mono, from, noise[mc]); if (!on) continue;
          double d = (arrival(*on) - double(pt)) / 1e6; if (d > 0 && d < 1000) delays.push_back(d);
        }
        SDL_DestroyAudioStream(ost);
        if (delays.size() < 3) { std::printf("  FAIL: heard %zu of 5 clicks on ch%d. Not saved.\n", delays.size(), mc); failed = true; }
        else {
          std::sort(delays.begin(), delays.end()); double med = delays[delays.size() / 2], spread = delays.back() - delays.front();
          std::printf("  %zu of 5 clicks heard on ch%d: round trip median %.1f ms, spread %.1f ms\n", delays.size(), mc, med, spread);
          if (spread > 30) { std::puts("  FAIL: spread over 30 ms, measurement unreliable. Not saved."); failed = true; }
          else { cal.latencyMs = med; changed = true; std::puts("  (includes output queue, device buffers, sound travel and input buffering, polled at ~1 ms; a rough estimate)"); }
        }
      }
    }
  }
  SDL_DestroyAudioStream(cap.st); SDL_Quit();
  if (changed && save && !failed) {
    std::filesystem::create_directories(std::filesystem::path(configPath()).parent_path());
    std::ofstream f(configPath(), std::ios::trunc); f << formatCalibration(cal);
    std::printf("saved %s\n", configPath().c_str());
  } else if (changed && failed) std::puts("not saved: a step failed; rerun it with --step");
  return failed ? 1 : 0;
}
