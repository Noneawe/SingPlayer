// Microphone diagnostics: lists capture devices, shows per-channel levels and pitch. Captured audio is analysed in memory only, never stored.
#include "audio/pitch_yin.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
static double db(double v) { return v > 1e-9 ? 20 * std::log10(v) : -180; }
int main(int argc, char** argv) {
  const char* want = nullptr; double secs = 10; bool list = false;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--list-audio-devices") list = true;
    else if (a == "--device" && i + 1 < argc) want = argv[++i];
    else if (a == "--seconds" && i + 1 < argc) secs = std::atof(argv[++i]);
    else { std::fprintf(stderr, "usage: karaoke-mic --list-audio-devices | [--device <name substring>] [--seconds N]\n"); return 2; }
  }
  if (!SDL_Init(SDL_INIT_AUDIO)) { std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError()); return 1; }
  std::printf("audio driver: %s\n", SDL_GetCurrentAudioDriver());
  int n = 0; SDL_AudioDeviceID* ids = SDL_GetAudioRecordingDevices(&n);
  SDL_AudioDeviceID pick = 0; std::string pickName;
  for (int i = 0; i < n; i++) {
    SDL_AudioSpec sp{}; int frames = 0; const char* name = SDL_GetAudioDeviceName(ids[i]);
    SDL_GetAudioDeviceFormat(ids[i], &sp, &frames);
    std::printf("capture[%d] id=%u \"%s\" native: %d ch, %d Hz, fmt 0x%x, buffer %d frames\n", i, ids[i], name ? name : "?", sp.channels, sp.freq, sp.format, frames);
    if (!pick && want && name && std::strstr(name, want)) { pick = ids[i]; pickName = name; }
  }
  int nout = 0; SDL_AudioDeviceID* outs = SDL_GetAudioPlaybackDevices(&nout);
  for (int i = 0; i < nout; i++) std::printf("playback[%d] id=%u \"%s\"\n", i, outs[i], SDL_GetAudioDeviceName(outs[i]));
  SDL_free(outs);
  if (list) { SDL_free(ids); SDL_Quit(); return 0; }
  if (!pick) { std::fprintf(stderr, "no capture device%s%s\n", want ? " matching " : "", want ? want : ""); SDL_free(ids); SDL_Quit(); return 1; }
  SDL_free(ids);
  SDL_AudioSpec nat{}; SDL_GetAudioDeviceFormat(pick, &nat, nullptr);
  const int ch = std::max(1, std::min(nat.channels, 8)); const int sr = nat.freq > 0 ? nat.freq : 48000;
  SDL_AudioSpec want_spec{SDL_AUDIO_F32, ch, sr};   // request native channel count: no downmix, no duplicate
  SDL_AudioStream* st = SDL_OpenAudioDeviceStream(pick, &want_spec, nullptr, nullptr);
  if (!st) { std::fprintf(stderr, "open: %s\n", SDL_GetError()); SDL_Quit(); return 1; }
  SDL_AudioSpec got{}; SDL_GetAudioDeviceFormat(pick, &got, nullptr);
  std::printf("using \"%s\": %d ch, %d Hz (device native %d ch)\n", pickName.c_str(), ch, sr, got.channels);
  SDL_ResumeAudioStreamDevice(st);
  const size_t win = 4096;
  std::vector<std::vector<float>> ring(ch);      // last `win` samples per channel
  std::vector<double> minRms(ch, 1e9), maxRms(ch, 0), peak(ch, 0), cross(ch * ch, 0);
  size_t totalFrames = 0, reports = 0; std::vector<double> totalSq(ch, 0);
  std::vector<float> buf(4096 * ch); Uint64 t0 = SDL_GetTicks(), lastRep = t0; size_t repFrames = 0; std::vector<double> repSq(ch, 0), repPk(ch, 0);
  std::printf("level dBFS per channel (rms/peak), detected pitch per channel (midi note, hz); speak or sing into one mic at a time\n");
  while (SDL_GetTicks() - t0 < secs * 1000) {
    int got_b = SDL_GetAudioStreamData(st, buf.data(), int(buf.size() * sizeof(float)));
    if (got_b <= 0) { SDL_Delay(5); }
    else {
      size_t frames = size_t(got_b) / sizeof(float) / ch;
      for (size_t f = 0; f < frames; f++) for (int c = 0; c < ch; c++) {
        float v = buf[f * ch + c]; repSq[c] += double(v) * v; totalSq[c] += double(v) * v; repPk[c] = std::max(repPk[c], double(std::fabs(v)));
        peak[c] = std::max(peak[c], double(std::fabs(v)));
        ring[c].push_back(v);
        for (int d = c + 1; d < ch; d++) cross[c * ch + d] += double(v) * buf[f * ch + d];
      }
      repFrames += frames; totalFrames += frames;
      for (auto& r : ring) if (r.size() > win) r.erase(r.begin(), r.end() - win);
    }
    Uint64 now = SDL_GetTicks();
    if (now - lastRep >= 500 && repFrames) {
      std::printf("%5.1fs", (now - t0) / 1000.0);
      for (int c = 0; c < ch; c++) {
        double rms = std::sqrt(repSq[c] / repFrames); minRms[c] = std::min(minRms[c], rms); maxRms[c] = std::max(maxRms[c], rms);
        std::printf("  ch%d %6.1f/%6.1f", c, db(rms), db(repPk[c]));
        if (ring[c].size() >= win) { auto p = kc::yinEstimate(ring[c], sr); if (p.voiced) std::printf(" [%5.1f %6.1fHz]", p.midi, p.hz); else std::printf(" [   -         ]"); }
        repSq[c] = 0; repPk[c] = 0;
      }
      std::printf("\n"); repFrames = 0; lastRep = now; reports++;
    }
  }
  double secsGot = double(totalFrames) / sr;
  std::printf("summary: %.1f s captured (wall %.1f s)\n", secsGot, secs);
  for (int c = 0; c < ch; c++) std::printf("  ch%d: avg rms %.1f dBFS, interval rms %.1f..%.1f dBFS, peak %.1f dBFS%s\n", c, db(std::sqrt(totalSq[c] / std::max<size_t>(totalFrames, 1))), db(minRms[c]), db(maxRms[c]), db(peak[c]), peak[c] >= 0.999 ? " CLIPPED" : "");
  for (int c = 0; c < ch; c++) for (int d = c + 1; d < ch; d++) {
    double den = std::sqrt(totalSq[c] * totalSq[d]);
    std::printf("  corr ch%d/ch%d: %.3f%s\n", c, d, den > 0 ? cross[c * ch + d] / den : 0.0, den > 0 && std::fabs(cross[c * ch + d] / den) > 0.98 ? "  (identical: duplicated or mono)" : "");
  }
  SDL_DestroyAudioStream(st); SDL_Quit(); return reports ? 0 : 1;
}
