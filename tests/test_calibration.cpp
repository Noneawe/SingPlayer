#include "audio/calibration.hpp"
#include <cassert>
#include <cmath>
#include <random>
using namespace kc;
int main() {
  assert(recommendGate(0.004) > 0.0119 && recommendGate(0.004) < 0.0121 && recommendGate(0) == 0.003 && recommendGate(1) == 0.05 && recommendGate(NAN) == 0.003);
  { double r[] = {0.30, 0.02}; auto p = pickChannel(r); assert(p.ok && p.channel == 0 && p.ratioDb > 20); }
  { double r[] = {0.10, 0.12}; auto p = pickChannel(r); assert(!p.ok && p.channel == 1); }   // ambiguous: 1.6 dB
  { double r[] = {0.0, 0.0}; assert(pickChannel(r).channel == -1); double one[] = {0.5}; assert(pickChannel(one).channel == -1); }
  { double r[] = {0.0, 0.2}; auto p = pickChannel(r); assert(p.ok && p.channel == 1); }
  std::vector<float> x(48000); std::mt19937 g(2); std::normal_distribution<double> n(0, 0.004); for (auto& v : x) v = float(n(g));
  for (int i = 0; i < 240; i++) x[20000 + i] += 0.5f * float(std::sin(2 * M_PI * 1000 * i / 48000));
  assert(findOnset(x, 0, 0.004).value() >= 20000 && findOnset(x, 0, 0.004).value() < 20040);
  assert(!findOnset(x, 21000, 0.004));          // nothing after the click
  assert(!findOnset(x, 99999, 0.004));
  Calibration c; c.device = "Mic A"; c.channels = 2; c.gate = {0.012, 0.015}; c.player[0] = 1; c.player[1] = 0; c.latencyMs = 87.5;
  auto r = parseCalibration(formatCalibration(c)); assert(r && r->device == "Mic A" && r->channels == 2 && r->gate.size() == 2 && std::fabs(r->gate[1] - 0.015) < 1e-9 && r->player[0] == 1 && r->player[1] == 0 && *r->latencyMs == 87.5);
  assert(!parseCalibration("") && !parseCalibration("# only comment\n") && !parseCalibration("garbage"));
  assert(!parseCalibration("channels=0\n") && !parseCalibration("channels=2\nplayer1=5\n") && !parseCalibration("gate0=2\n") && !parseCalibration("latency_ms=-1\n") && !parseCalibration("channels=2\ngate0=0.1\ngate5=0.1\n"));
  assert(parseCalibration("future_key=1\nchannels=2\n"));   // unknown keys ignored
  assert(!parseCalibration(std::string(5000, 'a')));
  Calibration d; d.channels = 2; d.device = "evil\nchannels=7"; auto pd = parseCalibration(formatCalibration(d)); assert(pd && pd->channels == 2);   // newline in a name cannot inject a key
  std::mt19937 rr(3); std::string base = formatCalibration(c);
  for (int i = 0; i < 20000; i++) { std::string m = base; for (int k = 0; k < 3; k++) m[rr() % m.size()] = char(rr()); (void)parseCalibration(m); }
}
