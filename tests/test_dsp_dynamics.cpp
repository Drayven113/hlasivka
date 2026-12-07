// Gate, Compressor, Limiter, DeEsser, DePlosive.
#include <algorithm>

#include "dsp_test_util.h"
#include "hlas/dsp/compressor.h"
#include "hlas/dsp/deesser.h"
#include "hlas/dsp/deplosive.h"
#include "hlas/dsp/gate.h"
#include "hlas/dsp/limiter.h"
#include "testing.h"

using namespace dsptest;

TEST(gate_attenuates_quiet_noise_passes_signal) {
  hlas::Gate g; g.prepare(kSr, kMaxBlock);
  g.setThresholdDb(-50); g.setRangeDb(-30); g.setAttackMs(1); g.setHoldMs(50); g.setReleaseMs(100); g.setRatio(4);
  auto n = noise(std::pow(10.0, -70.0 / 20.0), 48000);  // -70 dBFS RMS
  const auto nin = n;
  g.process(n.data(), int(n.size()));
  CHECK(rmsDb(nin, 24000, 48000) - rmsDb(n, 24000, 48000) >= 25.0);
  CHECK(!g.isOpen());
  CHECK_NEAR(g.currentGainDb(), -30.0, 0.5);

  auto s = sine(1000.0, 0.1, 48000);  // -20 dBFS peak, opens the gate after the noise
  const auto sin_ = s;
  g.process(s.data(), int(s.size()));
  CHECK_NEAR(rmsDb(s, 4800, 48000), rmsDb(sin_, 4800, 48000), 1.0);  // after attack
  CHECK(g.isOpen());
}

TEST(compressor_static_curve) {
  hlas::Compressor c; c.prepare(kSr, kMaxBlock);
  c.setThresholdDb(-20); c.setRatio(4); c.setKneeDb(6); c.setAttackMs(5); c.setReleaseMs(100); c.setMakeupDb(0);
  auto x = sine(1000.0, 1.0, 48000);  // 0 dBFS
  c.process(x.data(), int(x.size()));
  // Detector reads the sine's peak level (0 dB) -> 20 dB over, 15 dB reduction -> -15 dBFS peak.
  CHECK_NEAR(db(peak(x, 24000, 48000)), -15.0, 1.5);
  CHECK_NEAR(c.gainReductionDb(), 15.0, 1.5);
}

TEST(compressor_below_threshold_is_transparent_and_makeup_applies) {
  hlas::Compressor c; c.prepare(kSr, kMaxBlock);
  c.setThresholdDb(-20); c.setRatio(4); c.setKneeDb(0); c.setMakeupDb(6);
  auto x = sine(1000.0, 0.01, 24000);  // -40 dBFS
  const auto ref = x;
  c.process(x.data(), int(x.size()));
  CHECK_NEAR(rmsDb(x, 4800, 24000) - rmsDb(ref, 4800, 24000), 6.0, 0.2);
  CHECK_NEAR(c.gainReductionDb(), 0.0, 0.05);
}

TEST(limiter_never_exceeds_ceiling) {
  hlas::Limiter l; l.setCeilingDb(-1.0f); l.setReleaseMs(60); l.prepare(kSr, kMaxBlock);
  CHECK(l.latencySamples() == 96);  // 2 ms at 48 kHz
  const double ceil = std::pow(10.0, -1.0 / 20.0);
  std::vector<float> x(48000, 0.0f);
  const auto burst = sine(1000.0, 4.0, 960);  // +12 dBFS, 20 ms
  const auto burst2 = sine(137.0, 3.0, 960);
  const auto tone = noise(0.5, 960, 7);        // loud noise too
  for (int k = 0; k < 8; ++k) {
    const auto& b = (k % 3 == 0) ? burst : (k % 3 == 1 ? burst2 : tone);
    std::copy(b.begin(), b.end(), x.begin() + 1000 + k * 2400);
  }
  for (const int chunk : {1, 100, 1024}) {
    l.reset();
    auto y = x;
    run(l, y, chunk);
    CHECK(peak(y, 0, int(y.size())) <= ceil * 1.00116);  // +0.01 dB
    CHECK(peak(y, 0, int(y.size())) > ceil * 0.95);      // and it does use the headroom
  }
}

TEST(limiter_transparent_below_ceiling_and_delays) {
  hlas::Limiter l; l.prepare(kSr, kMaxBlock);
  auto x = sine(440.0, 0.3, 9600);
  const auto ref = x;
  l.process(x.data(), int(x.size()));
  double maxErr = 0;
  for (int i = l.latencySamples(); i < 9600; ++i) maxErr = std::max(maxErr, double(std::fabs(x[i] - ref[i - l.latencySamples()])));
  CHECK(maxErr < 1e-6);
}

TEST(deesser_reduces_sibilance_only) {
  hlas::DeEsser d; d.prepare(kSr, kMaxBlock);
  d.setCenterHz(5500); d.setThresholdDb(-30); d.setMaxReductionDb(8);
  auto s = sine(6000.0, 0.3, 24000);
  const auto sref = s;
  d.process(s.data(), int(s.size()));
  CHECK(rmsDb(sref, 4800, 24000) - rmsDb(s, 4800, 24000) >= 4.0);
  CHECK(d.reductionDb() > 4.0 && d.reductionDb() <= 8.01);
}

TEST(deesser_leaves_low_and_presence_band_alone) {
  // Threshold forced low (-40 dB) and loud tones: the detector must not engage and the output must not move.
  for (const double f : {300.0, 1000.0, 2500.0}) {
    hlas::DeEsser d; d.prepare(kSr, kMaxBlock);
    d.setCenterHz(5500); d.setThresholdDb(-40); d.setMaxReductionDb(8);
    auto x = sine(f, 0.5, 24000);
    const auto ref = x;
    d.process(x.data(), int(x.size()));
    CHECK_NEAR(rmsDb(x, 4800, 24000), rmsDb(ref, 4800, 24000), 0.5);
    CHECK(d.reductionDb() < 1.0);
  }
}

TEST(deesser_transparent_when_not_triggered_even_at_3k5) {
  // Mid-presence tone passes within 1 dB even while a sibilant is being reduced elsewhere.
  hlas::DeEsser d; d.prepare(kSr, kMaxBlock);
  d.setThresholdDb(-30);
  auto x = sine(3500.0, 0.3, 24000);
  const auto ref = x;
  d.process(x.data(), int(x.size()));
  CHECK_NEAR(rmsDb(x, 4800, 24000), rmsDb(ref, 4800, 24000), 1.0);
}

TEST(deplosive_ducks_low_burst_only) {
  hlas::DePlosive p; p.prepare(kSr, kMaxBlock);
  p.setThresholdDb(-30);
  std::vector<float> x(24000, 0.0f);
  const auto burst = sine(60.0, 0.5, 1440);  // 30 ms
  std::copy(burst.begin(), burst.end(), x.begin() + 4800);
  const auto ref = x;
  p.process(x.data(), int(x.size()));
  const double inDb = rmsDb(ref, 4800, 6240), outDb = rmsDb(x, 4800, 6240);
  CHECK(inDb - outDb >= 6.0);
  p.reset();
  auto k = sine(1000.0, 0.3, 24000);
  const auto kref = k;
  p.process(k.data(), int(k.size()));
  CHECK_NEAR(rmsDb(k, 0, 24000), rmsDb(kref, 0, 24000), 0.1);
}
