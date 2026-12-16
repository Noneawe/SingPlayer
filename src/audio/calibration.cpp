#include "audio/calibration.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
namespace kc {
double recommendGate(double n) { return std::clamp(3.0 * (std::isfinite(n) ? n : 0.0), 0.003, 0.05); }
ChannelPick pickChannel(std::span<const double> rms, double minDb) {
  ChannelPick p; if (rms.size() < 2) return p;
  size_t best = 0; for (size_t i = 1; i < rms.size(); i++) if (rms[i] > rms[best]) best = i;
  double second = 0; for (size_t i = 0; i < rms.size(); i++) if (i != best) second = std::max(second, rms[i]);
  if (!(rms[best] > 0)) return p;
  p.channel = int(best); p.ratioDb = second > 0 ? 20 * std::log10(rms[best] / second) : 120; p.ok = p.ratioDb >= minDb;
  return p;
}
std::optional<size_t> findOnset(std::span<const float> x, size_t from, double noise) {
  const double thr = std::max(8 * noise, 0.02);
  for (size_t i = from; i < x.size(); i++) if (std::fabs(x[i]) > thr) return i;
  return std::nullopt;
}
std::string formatCalibration(const Calibration& c) {
  std::string o = "# karaoke calibration (settings only)\n"; char b[96];
  std::string dev; for (char ch : c.device) if (ch != '\n' && ch != '\r') dev += ch;
  o += "device=" + dev + "\n"; o += "channels=" + std::to_string(c.channels) + "\n";
  for (size_t i = 0; i < c.gate.size(); i++) { std::snprintf(b, sizeof b, "gate%zu=%.6f\n", i, c.gate[i]); o += b; }
  for (int i = 0; i < 2; i++) if (c.player[i] >= 0) o += "player" + std::to_string(i + 1) + "=" + std::to_string(c.player[i]) + "\n";
  if (c.latencyMs) { std::snprintf(b, sizeof b, "latency_ms=%.1f\n", *c.latencyMs); o += b; }
  return o;
}
std::expected<Calibration, Err> parseCalibration(std::string_view t) {
  if (t.size() > 4096) return std::unexpected(Err::Format);
  Calibration c; bool any = false;
  while (!t.empty()) {
    size_t nl = t.find('\n'); std::string_view line = t.substr(0, nl); t = nl == std::string_view::npos ? std::string_view{} : t.substr(nl + 1);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    if (line.empty() || line[0] == '#') continue;
    size_t eq = line.find('='); if (eq == std::string_view::npos) return std::unexpected(Err::Format);
    std::string_view k = line.substr(0, eq), v = line.substr(eq + 1);
    auto num = [&](auto& out) { auto r = std::from_chars(v.data(), v.data() + v.size(), out); return r.ec == std::errc() && r.ptr == v.data() + v.size(); };
    if (k == "device") { c.device = std::string(v); any = true; }
    else if (k == "channels") { if (!num(c.channels) || c.channels < 1 || c.channels > 8) return std::unexpected(Err::Format); any = true; }
    else if (k.size() == 5 && k.substr(0, 4) == "gate" && k[4] >= '0' && k[4] <= '7') {
      double g = 0; if (!num(g) || !(g >= 0 && g <= 1)) return std::unexpected(Err::Format);
      size_t i = k[4] - '0'; if (c.gate.size() <= i) c.gate.resize(i + 1, 0.005); c.gate[i] = g; any = true;
    } else if (k == "player1" || k == "player2") { int p = -1; if (!num(p) || p < 0 || p > 7) return std::unexpected(Err::Format); c.player[k[6] - '1'] = p; any = true; }
    else if (k == "latency_ms") { double l = 0; if (!num(l) || !(l >= 0 && l <= 2000)) return std::unexpected(Err::Format); c.latencyMs = l; any = true; }
  }
  if (!any) return std::unexpected(Err::Format);
  if (c.channels && c.gate.size() > size_t(c.channels)) return std::unexpected(Err::Format);
  for (int p : c.player) if (p >= 0 && c.channels && p >= c.channels) return std::unexpected(Err::Format);
  return c;
}
}
