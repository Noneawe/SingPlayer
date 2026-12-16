#pragma once
#include "core/read_only_source.hpp"
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
namespace kc {
// Settings only (CLAUDE.md allows calibration to persist); never any media.
struct Calibration {
  std::string device;            // capture device name it was measured on
  int channels = 0;
  std::vector<double> gate;      // per channel: minimum frame RMS (linear, full scale = 1) below which pitch is not tracked
  int player[2] = {-1, -1};      // capture channel of player 1 / 2, -1 = not measured
  std::optional<double> latencyMs;  // measured output->mic round trip, see calibrate.cpp for what it includes
};
std::expected<Calibration, Err> parseCalibration(std::string_view text);   // key=value lines, <= 4 KiB, unknown keys ignored
std::string formatCalibration(const Calibration& c);
double recommendGate(double noiseRms);   // 3x noise floor, clamped to [0.003, 0.05]
struct ChannelPick { int channel = -1; double ratioDb = 0; bool ok = false; };
// Loudest channel and its margin over the runner-up. ok only if the margin >= minRatioDb (else the signal is ambiguous or crosstalk-dominated).
ChannelPick pickChannel(std::span<const double> rms, double minRatioDb = 6.0);
// First sample at/after `from` whose |x| exceeds max(8 * noiseRms, 0.02); index or nullopt. Pure, testable.
std::optional<size_t> findOnset(std::span<const float> x, size_t from, double noiseRms);
}
