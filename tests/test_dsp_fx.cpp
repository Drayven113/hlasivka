// Saturation, Denoiser, LoudnessMeter.
#include <algorithm>

#include "dsp_test_util.h"
#include "hlas/dsp/denoiser.h"
#include "hlas/dsp/loudness_meter.h"
#include "hlas/dsp/saturation.h"
#include "testing.h"

using namespace dsptest;

TEST(saturation_drive0_mix0_is_transparent) {
  hlas::Saturation s; s.setDriveDb(0); s.setMix(0); s.prepare(kSr, kMaxBlock);
  auto x = noise(0.2, 9600);
  const auto ref = x;
  s.process(x.data(), int(x.size()));
  const int L = s.latencySamples();
  double maxErr = 0;
  for (int i = L; i < 9600; ++i) maxErr = std::max(maxErr, double(std::fabs(x[i] - ref[i - L])));
  CHECK(L > 0);
  CHECK(maxErr < 1e-6);
}

TEST(saturation_wet_path_aligned_with_dry) {
  // Low level -> tanh is linear, so wet (mix 1) must equal the delayed input times the comp gain (~1.02 at 0 dB).
  hlas::Saturation s; s.setDriveDb(0); s.setMix(1); s.prepare(kSr, kMaxBlock);
  auto x = sine(500.0, 0.002, 9600);
  const auto ref = x;
  s.process(x.data(), int(x.size()));
  const int L = s.latencySamples();
  CHECK_NEAR(rms(x, 4800, 9600) / rms(ref, 4800 - L, 9600 - L), 1.0208, 0.01);
  double maxErr = 0;
  for (int i = 4800; i < 9600; ++i) maxErr = std::max(maxErr, double(std::fabs(x[i] / 1.0208 - ref[i - L])));
  CHECK(maxErr < 2e-5);
}

TEST(saturation_distorts_bounded_and_level_compensated) {
  hlas::Saturation s; s.setDriveDb(12); s.setMix(1); s.prepare(kSr, kMaxBlock);
  auto x = sine(300.0, 0.25, 24000);  // reference level: -12 dBFS peak
  const auto ref = x;
  s.process(x.data(), int(x.size()));
  CHECK_NEAR(rmsDb(x, 4800, 24000), rmsDb(ref, 4800, 24000), 1.5);
  CHECK(toneDb(x, 900.0, 4800, 24000) > -60.0);  // 3rd harmonic present
  CHECK(peak(x, 4800, 24000) < 1.0);
}

TEST(saturation_oversampling_limits_aliasing) {
  // 10 kHz at heavy drive: 3rd harmonic (30 kHz) would alias to 18 kHz without oversampling.
  hlas::Saturation s; s.setDriveDb(24); s.setMix(1); s.prepare(kSr, kMaxBlock);
  auto x = sine(10000.0, 0.25, 48000);
  s.process(x.data(), int(x.size()));
  CHECK(toneDb(x, 18000.0, 4800, 48000) - toneDb(x, 10000.0, 4800, 48000) < -40.0);
}

namespace {
// Voiced-like test signal: 120 Hz glottal pulse train through three formant resonators, syllabic envelope.
std::vector<float> voice(int n, double rmsOnDb) {
  std::vector<float> v(n);
  const double F[3] = {700, 1200, 2600}, BW[3] = {100, 120, 200};
  double y1[3] = {}, y2[3] = {}, a1[3], a2[3];
  for (int k = 0; k < 3; ++k) { const double r = std::exp(-kPi * BW[k] / kSr); a1[k] = 2 * r * std::cos(2 * kPi * F[k] / kSr); a2[k] = -r * r; }
  for (int i = 0; i < n; ++i) {
    const double in = (i % 400 == 0) ? 1.0 : 0.0;
    double out = 0;
    for (int k = 0; k < 3; ++k) { const double y = in + a1[k] * y1[k] + a2[k] * y2[k]; y2[k] = y1[k]; y1[k] = y; out += y; }
    const double t = std::fmod(i / kSr, 0.4);  // 0.4 s syllables: 0.25 s voiced, smooth edges
    const double env = t < 0.25 ? 0.5 - 0.5 * std::cos(2 * kPi * t / 0.25) : 0.0;
    v[i] = static_cast<float>(out * env);
  }
  // normalise RMS of the voiced part
  double e = 0; int c = 0;
  for (int i = 0; i < n; ++i) if (std::fmod(i / kSr, 0.4) < 0.25) { e += double(v[i]) * v[i]; ++c; }
  const double g = std::pow(10.0, rmsOnDb / 20.0) / std::sqrt(e / c);
  for (auto& x : v) x = static_cast<float>(x * g);
  return v;
}
}  // namespace

TEST(denoiser_reduces_white_gaussian_noise) {
  // Cheap-mic hiss is near white: RNNoise alone barely touches it (~1 dB), the spectral stage removes it.
  for (const double levelDb : {-40.0, -50.0})
    for (const uint32_t seed : {1u, 2u}) {
      hlas::Denoiser d; d.prepare(kSr, kMaxBlock); d.setAmount(1.0f);
      CHECK(d.active() && d.latencySamples() == 2 * 480 + 512);
      auto x = gaussNoise(std::pow(10.0, levelDb / 20.0), 144000, seed);
      const auto ref = x;
      run(d, x, 256);
      CHECK(rmsDb(ref, 96000, 144000) - rmsDb(x, 96000, 144000) >= 10.0);
    }
}

TEST(denoiser_reduces_pink_noise_at_minus40) {
  hlas::Denoiser d; d.prepare(kSr, kMaxBlock); d.setAmount(1.0f);
  auto x = pinkNoise(0.01, 144000);  // -40 dBFS RMS
  const auto ref = x;
  run(d, x, 256);
  CHECK(rmsDb(ref, 96000, 144000) - rmsDb(x, 96000, 144000) >= 10.0);
}

TEST(denoiser_preserves_voiced_signal_level) {
  // Ruling: if RNNoise suppressed pure tones, a harmonic pulse train through formant resonators with a
  // syllabic envelope would stand in for voice. In this build plain sines pass too (440 Hz: 0.0 dB), but the
  // pulse-train "voice" is closer to speech and stays the test signal (see voice() above).
  hlas::Denoiser d; d.prepare(kSr, kMaxBlock); d.setAmount(1.0f);
  auto x = voice(192000, -26.0);
  const auto ref = x;
  run(d, x, 480);
  const int L = d.latencySamples();
  // Compare the voiced part of the last second (input at i, output at i + latency).
  double ei = 0, eo = 0; int c = 0;
  for (int i = 96000; i < 190000 - L; ++i)
    if (std::fmod(i / kSr, 0.4) < 0.25) { ei += double(ref[i]) * ref[i]; eo += double(x[i + L]) * x[i + L]; ++c; }
  CHECK_NEAR(db(std::sqrt(eo / c)), db(std::sqrt(ei / c)), 6.0);
  CHECK(d.vadProbability() >= 0.0f && d.vadProbability() <= 1.0f);
}

TEST(denoiser_amount0_is_latency_aligned_dry_and_inactive_at_44k1) {
  hlas::Denoiser d; d.prepare(kSr, kMaxBlock); d.setAmount(0.0f);
  auto x = noise(0.1, 9600);
  const auto ref = x;
  run(d, x, 77);
  double maxErr = 0;
  for (int i = d.latencySamples(); i < 9600; ++i) maxErr = std::max(maxErr, double(std::fabs(x[i] - ref[i - d.latencySamples()])));
  CHECK(maxErr < 1e-6);
  hlas::Denoiser d2; d2.prepare(44100.0, kMaxBlock);
  auto y = noise(0.1, 2000);
  const auto yref = y;
  d2.process(y.data(), int(y.size()));
  CHECK(!d2.active() && d2.latencySamples() == 0 && y == yref);
}

TEST(loudness_meter_sine_minus20_reads_minus23_lufs) {
  // BS.1770 single channel: L = -0.691 + 10*log10(mean square of K-weighted signal).
  // 1 kHz sine, 0.1 peak: mean square 0.005; K-weighting at 1 kHz is +0.69 dB (stage 1 shelf, RLB ~0 dB)
  // -> L = -0.691 + (-23.01) + 0.69 = -23.01 LUFS (the -3.01 LUFS = 0 dBFS-sine reference, minus 20 dB).
  hlas::LoudnessMeter m; m.prepare(kSr, kMaxBlock);
  auto x = sine(1000.0, 0.1, 5 * 48000);
  run(m, x, 480);
  CHECK_NEAR(m.momentaryLufs(), -23.01, 1.0);
  CHECK_NEAR(m.shortTermLufs(), -23.01, 1.0);
  CHECK_NEAR(m.integratedLufs(), -23.01, 1.0);
  CHECK_NEAR(m.truePeakDb(), -20.0, 0.3);
  CHECK(x == sine(1000.0, 0.1, 5 * 48000));  // meter does not touch the audio
  m.reset();
  CHECK(m.momentaryLufs() <= -70.0);
  CHECK(m.truePeakDb() <= -100.0);
  hlas::LoudnessMeter dm; dm.prepare(kSr, kMaxBlock, true);
  auto y = sine(1000.0, 0.1, 2 * 48000);
  dm.process(y.data(), int(y.size()));
  CHECK_NEAR(dm.momentaryLufs(), -20.0, 1.0);  // dual mono counts the channel twice: +3 LU
}

TEST(denoiser_wet_path_lands_at_reported_latency) {
  // Dry and RNNoise output must line up, or mixing them comb-filters the voice (sounds robotic / doubled).
  hlas::Denoiser d; d.prepare(kSr, kMaxBlock); d.setAmount(1.0f);
  auto x = voice(96000, -20.0);
  const auto ref = x;
  run(d, x, 256);
  int best = -1; double bv = -1;
  for (int lag = 0; lag < 2500; ++lag) {
    double c = 0;
    for (int i = 48000; i < 90000; ++i) c += double(ref[i]) * x[i + lag];
    if (c > bv) { bv = c; best = lag; }
  }
  CHECK(std::abs(best - d.latencySamples()) <= 2);
}

#include "hlas/dsp/leveler.h"
TEST(leveler_lifts_quiet_voice_and_holds_in_pauses) {
  hlas::Leveler l; l.prepare(kSr); l.setTargetDb(-23.0f); l.setMaxGainDb(12.0f);
  auto x = voice(96000, -35.0);  // "leaned back": 12 dB under target

  for (int off = 0; off < 96000; off += 480) l.process(x.data() + off, 480, 0.9f);
  CHECK(l.gainDb() > 8.0f && l.gainDb() <= 12.0f);
  const float held = l.gainDb();
  std::vector<float> noiseBlock(4800, 0.001f);
  for (int off = 0; off < 4800; off += 480) l.process(noiseBlock.data() + off, 480, 0.05f);  // pause: no voice
  CHECK(l.gainDb() == held);
}
