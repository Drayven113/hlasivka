// SpectralNoiseReducer.
#include "dsp_test_util.h"
#include "hlas/dsp/spectral_noise_reducer.h"
#include "testing.h"

using namespace dsptest;

TEST(spectral_amount0_is_delayed_identity) {
  hlas::SpectralNoiseReducer s; s.prepare(kSr, kMaxBlock); s.setAmount(0.0f);
  auto x = noise(0.1, 9600);
  const auto ref = x;
  run(s, x, 77);
  const int L = s.latencySamples();
  double maxErr = 0;
  for (int i = L; i < 9600; ++i) maxErr = std::max(maxErr, double(std::fabs(x[i] - ref[i - L])));
  CHECK(L == 512);
  CHECK(maxErr < 1e-5);
}

TEST(spectral_tracks_and_removes_white_hiss) {
  for (const uint32_t seed : {1u, 2u, 3u}) {
    hlas::SpectralNoiseReducer s; s.prepare(kSr, kMaxBlock);
    auto x = gaussNoise(0.01, 144000, seed);  // -40 dBFS
    const auto ref = x;
    run(s, x, 300);
    CHECK(rmsDb(ref, 96000, 144000) - rmsDb(x, 96000, 144000) >= 12.0);
  }
}

TEST(spectral_reduction_param_limits_attenuation) {
  hlas::SpectralNoiseReducer s; s.prepare(kSr, kMaxBlock); s.setReductionDb(6.0f);
  auto x = gaussNoise(0.01, 144000);
  const auto ref = x;
  run(s, x, 300);
  const double red = rmsDb(ref, 96000, 144000) - rmsDb(x, 96000, 144000);
  CHECK(red >= 4.0 && red <= 7.5);
}

TEST(spectral_keeps_voice_over_hiss_and_cleans_the_gaps) {
  // Syllables (harmonic tone complex, 0.25 s on / 0.15 s off) over -50 dBFS white hiss.
  const int n = 192000;
  auto hiss = gaussNoise(std::pow(10.0, -50.0 / 20.0), n, 5);
  std::vector<float> in(n), clean(n, 0.0f);
  for (int i = 0; i < n; ++i) {
    const double t = std::fmod(i / kSr, 0.4);
    const double env = t < 0.25 ? 0.5 - 0.5 * std::cos(2 * kPi * t / 0.25) : 0.0;
    double v = 0; for (int h = 1; h <= 12; ++h) v += std::sin(2 * kPi * 140.0 * h * i / kSr) / h;
    clean[i] = static_cast<float>(0.08 * env * v);
    in[i] = clean[i] + hiss[i];
  }
  hlas::SpectralNoiseReducer s; s.prepare(kSr, kMaxBlock);
  auto out = in;
  run(s, out, 480);
  const int L = s.latencySamples();
  double ei = 0, eo = 0, gi = 0, go = 0; int c = 0, g = 0;
  for (int i = 96000; i < n - L - 2000; ++i) {
    const double t = std::fmod(i / kSr, 0.4);
    if (t > 0.08 && t < 0.2) { ei += double(clean[i]) * clean[i]; eo += double(out[i + L]) * out[i + L]; ++c; }
    if (t > 0.3 && t < 0.38) { gi += double(in[i]) * in[i]; go += double(out[i + L]) * out[i + L]; ++g; }
  }
  CHECK_NEAR(db(std::sqrt(eo / c)), db(std::sqrt(ei / c)), 1.5);       // voiced level preserved
  CHECK(db(std::sqrt(gi / g)) - db(std::sqrt(go / g)) >= 10.0);        // hiss in pauses removed
}

TEST(spectral_learned_profile_works_immediately_and_can_be_cleared) {
  hlas::SpectralNoiseReducer s; s.prepare(kSr, kMaxBlock);
  const auto prof = gaussNoise(0.01, 48000, 9);
  CHECK(!s.learnProfile(prof.data(), 100));  // too short
  CHECK(s.learnProfile(prof.data(), prof.size()));
  auto x = gaussNoise(0.01, 24000, 10);      // different realisation, no warm-up allowed
  const auto ref = x;
  run(s, x, 128);
  CHECK(s.hasProfile());
  CHECK(rmsDb(ref, 4800, 24000) - rmsDb(x, 4800, 24000) >= 10.0);
  s.clearProfile();
  auto y = gaussNoise(0.01, 480, 11);
  run(s, y, 128);
  CHECK(!s.hasProfile());
}
