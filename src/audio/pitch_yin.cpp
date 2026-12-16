#include "audio/pitch_yin.hpp"
#include <cmath>
#include <vector>
namespace kc {
double hzToMidi(double hz) { return 69.0 + 12.0 * std::log2(hz / 440.0); }
PitchEstimate yinEstimate(std::span<const float> x, double sr, double minHz, double maxHz, double thr, double minRms) {
  PitchEstimate out;
  if (!(sr > 0) || !(minHz > 0) || maxHz <= minHz) return out;
  const size_t tauMax = static_cast<size_t>(sr / minHz), tauMin = std::max<size_t>(2, static_cast<size_t>(sr / maxHz));
  if (x.size() < 2 * tauMax || tauMin + 2 >= tauMax) return out;   // need a window of at least 2 periods of the lowest pitch
  double e = 0; for (float v : x) { if (!std::isfinite(v)) return out; e += double(v) * v; }
  if (std::sqrt(e / x.size()) < minRms) return out;
  const size_t W = x.size() - tauMax;
  std::vector<double> d(tauMax + 1, 0.0);
  for (size_t tau = 1; tau <= tauMax; tau++) { double s = 0; for (size_t j = 0; j < W; j++) { double t = double(x[j]) - x[j + tau]; s += t * t; } d[tau] = s; }
  std::vector<double> n(tauMax + 1, 1.0); double run = 0;
  for (size_t tau = 1; tau <= tauMax; tau++) { run += d[tau]; n[tau] = run > 0 ? d[tau] * tau / run : 1.0; }
  size_t best = 0;
  for (size_t tau = tauMin; tau < tauMax; tau++)
    if (n[tau] < thr) { while (tau + 1 < tauMax && n[tau + 1] < n[tau]) tau++; best = tau; break; }
  if (!best) return out;   // no dip below threshold: unvoiced (rather than guessing the global minimum)
  double tau = double(best);                                    // parabolic interpolation
  if (best > 1 && best + 1 <= tauMax) {
    double a = n[best - 1], b = n[best], c = n[best + 1], den = a - 2 * b + c;
    if (den > 1e-12) tau += 0.5 * (a - c) / den;
  }
  out.voiced = true; out.hz = sr / tau; out.midi = hzToMidi(out.hz); out.confidence = 1.0 - n[best];
  return out;
}
}
