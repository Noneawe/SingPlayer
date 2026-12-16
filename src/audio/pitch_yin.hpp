#pragma once
#include <cstddef>
#include <span>
namespace kc {
struct PitchEstimate { bool voiced = false; double hz = 0, midi = 0, confidence = 0; };
// YIN (de Cheveigne & Kawahara 2002), single frame. Not real-time safe as written: allocates; keep the caller off the audio callback.
// Silence gate: rms below `minRms` is unvoiced. Voiced when the cumulative-mean-normalised difference dips below `threshold`.
PitchEstimate yinEstimate(std::span<const float> frame, double sampleRate, double minHz = 80, double maxHz = 1000,
                          double threshold = 0.15, double minRms = 0.005);
double hzToMidi(double hz);
}
