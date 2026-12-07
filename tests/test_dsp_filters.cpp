// Biquad, ParametricEq, util.
#include <algorithm>

#include "dsp_test_util.h"
#include "hlas/dsp/biquad.h"
#include "hlas/dsp/parametric_eq.h"
#include "hlas/dsp/util.h"
#include "testing.h"

using namespace dsptest;

namespace {
// Steady-state gain in dB of a sine through a block (skips the first 0.1 s).
template <class B> double gainDb(B& b, double f, double amp = 0.1) {
  auto x = sine(f, amp, 24000);
  const auto ref = x;
  b.process(x.data(), int(x.size()));
  return rmsDb(x, 4800, 24000) - rmsDb(ref, 4800, 24000);
}
}  // namespace

TEST(util_conversions) {
  CHECK_NEAR(hlas::dbToGain(-6.0206f), 0.5, 1e-3);
  CHECK_NEAR(hlas::gainToDb(2.0f), 6.0206, 1e-3);
  hlas::Smoothed s; s.prepare(48000, 10.0f); s.reset(0.0f); s.setTarget(1.0f);
  float v = 0; for (int i = 0; i < 480; ++i) v = s.next();  // one time constant
  CHECK_NEAR(v, 0.632, 0.01);
}

TEST(biquad_highpass_100hz) {
  hlas::Biquad b; b.prepare(kSr, kMaxBlock); b.setHighpass(100.0, 0.7071);
  CHECK(gainDb(b, 30.0) <= -15.0);
  b.reset();
  CHECK_NEAR(gainDb(b, 1000.0), 0.0, 0.5);
  CHECK_NEAR(b.magnitudeDb(100.0), -3.01, 0.1);  // helper agrees with the filter
}

TEST(biquad_peaking_plus6_at_1k) {
  hlas::Biquad b; b.prepare(kSr, kMaxBlock); b.setPeaking(1000.0, 6.0, 1.0);
  CHECK_NEAR(gainDb(b, 1000.0), 6.0, 0.5);
  CHECK_NEAR(b.magnitudeDb(1000.0), 6.0, 0.01);
  CHECK_NEAR(b.magnitudeDb(50.0), 0.0, 0.3);
}

TEST(biquad_all_types_sane) {
  hlas::Biquad b; b.prepare(kSr, kMaxBlock);
  b.setLowpass(1000, 0.7071);  CHECK_NEAR(b.magnitudeDb(10), 0.0, 0.01); CHECK(b.magnitudeDb(10000) < -30);
  b.setBandpass(1000, 1.0);    CHECK_NEAR(b.magnitudeDb(1000), 0.0, 0.01); CHECK(b.magnitudeDb(30) < -20);
  b.setNotch(1000, 2.0);       CHECK(b.magnitudeDb(1000) < -40); CHECK_NEAR(b.magnitudeDb(100), 0.0, 0.3);
  b.setLowShelf(200, 6, 0.7071);  CHECK_NEAR(b.magnitudeDb(20), 6.0, 0.2); CHECK_NEAR(b.magnitudeDb(10000), 0.0, 0.2);
  b.setHighShelf(5000, -4, 0.7071); CHECK_NEAR(b.magnitudeDb(20000), -4.0, 0.3); CHECK_NEAR(b.magnitudeDb(100), 0.0, 0.1);
}

TEST(eq_hpf_and_bands_response) {
  hlas::ParametricEq eq; eq.prepare(kSr, kMaxBlock);
  CHECK_NEAR(eq.responseDb(1000), 0.0, 1e-9);  // flat by default
  eq.setHpf(100.0f);
  eq.setPeak(0, {1000.0f, 6.0f, 1.0f, true});
  eq.setLowShelf({150.0f, 3.0f, 0.7071f, true});
  eq.setHighShelf({8000.0f, -3.0f, 0.7071f, true});
  CHECK(eq.responseDb(30.0) < -12.0);
  CHECK_NEAR(eq.responseDb(1000.0), 6.0, 0.7);
  CHECK_NEAR(eq.responseDb(18000.0), -3.0, 0.7);
  // Measured response matches the helper.
  auto x = sine(1000.0, 0.1, 24000);
  const double in = rmsDb(x, 4800, 24000);
  eq.process(x.data(), int(x.size()));
  CHECK_NEAR(rmsDb(x, 4800, 24000) - in, eq.responseDb(1000.0), 0.05);
  // Disabled band drops out of the curve.
  eq.setPeak(0, {1000.0f, 6.0f, 1.0f, false});
  CHECK(eq.responseDb(1000.0) < 1.0);
  eq.setHpf(0.0f);
  eq.setLowShelf({150.0f, 0.0f, 0.7071f, true});
  eq.setHighShelf({8000.0f, 0.0f, 0.7071f, true});
  CHECK_NEAR(eq.responseDb(30.0), 0.0, 1e-9);
}
