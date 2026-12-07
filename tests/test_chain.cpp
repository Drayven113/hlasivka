#include <cmath>
#include <cstdint>
#include <vector>

#include "dsp_test_util.h"
#include "hlas/profile_json.h"
#include "hlas/voice_chain.h"
#include "testing.h"

using namespace hlas;
using namespace dsptest;

namespace {
ChainParams allOff() {
  ChainParams p;
  p.gate.on = p.denoise.on = p.deplosive.on = p.eq.on = p.deesser.on = p.comp.on = p.saturation.on = false;
  p.limiter.ceilingDb = 0.0f; p.limiter.on = false;
  return p;
}
ChainParams allOn() {
  ChainParams p;
  p.saturation.on = true;
  p.effects.reverb.on = p.effects.pitch.on = p.effects.autotune.on = true;  // placeholder rack ignores these
  return p;
}
bool finiteAll(const std::vector<float>& v) { for (float x : v) if (!std::isfinite(x)) return false; return true; }
}  // namespace

TEST(chain_all_blocks_on_stays_finite_random_blocks) {
  VoiceChain c;
  c.prepare(kSr, 1024);
  c.setParams(allOn());
  const int n = 480000;  // 10 s
  auto x = noise(0.05, n);
  const auto s = sine(220.0, 0.4, n);
  for (int i = 0; i < n; ++i) x[i] += s[i];
  const int sizes[] = {1, 64, 480, 1024};
  uint32_t r = 7;
  size_t pos = 0;
  while (pos < x.size()) {
    r = r * 1664525u + 1013904223u;
    const int b = static_cast<int>(std::min<size_t>(sizes[(r >> 16) & 3], x.size() - pos));
    c.process(x.data() + pos, b);
    pos += static_cast<size_t>(b);
  }
  CHECK(finiteAll(x));
  CHECK(peak(x, 0, n) <= 1.0);
  CHECK(rmsDb(x, n / 2, n) > -40.0);  // something comes out
  CHECK(c.meters.outputMomentaryLufs.load() > -60.0f);
  CHECK(c.meters.outputPeakDb.load() <= 0.0f);
}

TEST(chain_sanitises_non_finite_input) {
  VoiceChain c;
  c.prepare(kSr, 480);
  c.setParams(allOn());
  auto x = sine(300.0, 0.3, 48000);
  x[1000] = NAN; x[2000] = INFINITY; x[3000] = -INFINITY;
  run(c, x, 480);
  CHECK(finiteAll(x));
}

TEST(chain_latency_matches_impulse_delay) {
  VoiceChain c;
  c.prepare(kSr, 480);
  c.setParams(allOff());
  const int lat = c.latencySamples();
  // the effects rack is a constant extra delay (pitch shifter latency) on top of the other blocks
  CHECK(lat >= 992 + 15 + 96 + 1000);
  std::vector<float> x(static_cast<size_t>(lat) + 3000, 0.0f);
  x[1000] = 0.5f;
  run(c, x, 480);
  int at = 0; float best = 0;
  for (int i = 0; i < static_cast<int>(x.size()); ++i) if (std::fabs(x[i]) > best) { best = std::fabs(x[i]); at = i; }
  CHECK(at == 1000 + lat);
}

TEST(chain_input_gain_and_meters) {
  VoiceChain c;
  c.prepare(kSr, 480);
  auto p = allOff();
  p.input.gainDb = 6.0f;
  c.setParams(p);
  auto x = sine(1000.0, 0.1, 48000);
  run(c, x, 480);
  CHECK_NEAR(toneDb(x, 1000.0, 24000, 47000), db(0.2), 0.3);
  CHECK_NEAR(c.meters.inputPeakDb.load(), db(0.1), 0.5);
  CHECK_NEAR(c.meters.inputRmsDb.load(), db(0.1 / std::sqrt(2.0)), 0.5);
  CHECK(c.meters.outputPeakDb.load() > -15.0f);
}

TEST(chain_params_change_applies_and_compressor_reduces) {
  VoiceChain c;
  c.prepare(kSr, 480);
  auto p = allOff();
  c.setParams(p);
  auto a = sine(1000.0, 0.5, 48000);
  run(c, a, 480);
  const double plain = toneDb(a, 1000.0, 24000, 47000);
  p.comp.on = true; p.comp.thresholdDb = -30.0f; p.comp.ratio = 6.0f; p.comp.makeupDb = 0.0f;
  c.setParams(p);
  auto b = sine(1000.0, 0.5, 48000);
  run(c, b, 480);
  CHECK(toneDb(b, 1000.0, 36000, 47000) < plain - 6.0);
  CHECK(c.meters.compGainReductionDb.load() > 6.0f);
}

TEST(chain_bypass_is_delayed_input) {
  VoiceChain c;
  c.setBypassAll(true);
  c.prepare(kSr, 1024);
  c.setParams(allOn());
  const int lat = c.latencySamples();
  const int n = 48000;
  auto in = noise(0.2, n, 99);
  auto out = in;
  uint32_t r = 3;
  size_t pos = 0;
  while (pos < out.size()) {
    r = r * 1664525u + 1013904223u;
    const int sizes[] = {1, 64, 480, 1024};
    const int b = static_cast<int>(std::min<size_t>(sizes[(r >> 16) & 3], out.size() - pos));
    c.process(out.data() + pos, b);
    pos += static_cast<size_t>(b);
  }
  double maxDiff = 0;
  for (int i = 0; i < n; ++i) maxDiff = std::fmax(maxDiff, std::fabs(out[i] - (i >= lat ? in[i - lat] : 0.0f)));
  CHECK(maxDiff == 0.0);
}

TEST(chain_bypass_toggle_crossfades_without_jump) {
  VoiceChain c;
  c.prepare(kSr, 480);
  c.setParams(allOff());  // chain output == input delayed by latency, so A and B are identical: no step at all
  auto x = sine(440.0, 0.3, 48000);
  const auto ref = x;
  const int lat = c.latencySamples();
  for (size_t i = 0; i < x.size(); i += 480) {
    c.setBypassAll((i / 480) % 20 >= 10);
    c.process(x.data() + i, 480);
  }
  double maxDiff = 0;
  for (int i = lat + 480; i < 48000; ++i) maxDiff = std::fmax(maxDiff, std::fabs(x[i] - ref[i - lat]));
  CHECK(maxDiff < 1e-3);
}

TEST(monitor_chain_low_latency) {
  MonitorChain m;
  m.prepare(kSr, 480);
  m.setParams(allOn());
  CHECK(m.latencySamples() <= 48);
  auto x = noise(0.1, 48000);
  const auto s = sine(200.0, 0.3, 48000);
  for (int i = 0; i < 48000; ++i) x[i] += s[i];
  x[500] = NAN;
  run(m, x, 64);
  CHECK(finiteAll(x));
  CHECK(peak(x, 0, 48000) <= 1.0);
  std::vector<float> imp(2000, 0.0f);
  imp[1000] = 0.1f;
  auto q = allOff();
  q.limiter.on = true; q.limiter.ceilingDb = -1.0f;
  m.setParams(q);
  m.reset();
  run(m, imp, 480);
  int at = 0; float best = 0;
  for (int i = 0; i < 2000; ++i) if (std::fabs(imp[i]) > best) { best = std::fabs(imp[i]); at = i; }
  CHECK(at - 1000 == m.latencySamples());
}

TEST(chain_params_survive_repeated_prepare) {
  VoiceChain c;
  auto p = allOff();
  p.eq.on = true; p.eq.hpfHz = 0.0f; p.eq.bands[2] = {true, 1000.0f, 9.0f, 1.0f};
  c.prepare(kSr, 480);
  c.setParams(p);
  c.prepare(kSr, 480);
  c.prepare(kSr, 480);  // device restart, no new setParams
  auto x = sine(1000.0, 0.05, 24000);
  run(c, x, 480);
  CHECK(toneDb(x, 1000.0, 12000, 23000) > db(0.05) + 7.0);

  MonitorChain m;
  m.prepare(kSr, 480);
  m.setParams(p);
  m.prepare(kSr, 480);
  auto y = sine(1000.0, 0.05, 24000);
  run(m, y, 480);
  CHECK(toneDb(y, 1000.0, 12000, 23000) > db(0.05) + 7.0);
}

TEST(monitor_chain_handles_block_larger_than_max) {
  const auto in = sine(300.0, 0.3, 5000);
  MonitorChain a, b;
  a.prepare(kSr, 64); b.prepare(kSr, 64);
  a.setParams(allOn()); b.setParams(allOn());
  auto big = in, small = in;
  a.process(big.data(), 5000);
  run(b, small, 64);
  CHECK(finiteAll(big));
  CHECK(big == small);
}
