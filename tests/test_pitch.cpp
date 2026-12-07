#include <algorithm>
#include <cmath>
#include <vector>

#include "dsp_test_util.h"
#include "hlas/analysis/music.h"
#include "hlas/analysis/pitch_detector.h"
#include "hlas/fx/pitch_shifter.h"
#include "testing.h"

using namespace hlas;
using namespace dsptest;

namespace {
double centsOff(double hz, double ref) { return 1200.0 * std::log2(hz / ref); }
// median voiced hz of track() frames in [t0, t1]
double medianHz(const std::vector<float>& x, double t0, double t1) {
  auto fr = PitchDetector::track(x.data(), x.size(), kSr);
  std::vector<double> v;
  for (auto& f : fr) if (f.timeS >= t0 && f.timeS <= t1 && f.hz > 0) v.push_back(f.hz);
  if (v.empty()) return 0.0;
  std::sort(v.begin(), v.end());
  return v[v.size() / 2];
}
}  // namespace

TEST(pitch_detector_sines_within_10_cents) {
  for (double f : {82.0, 110.0, 196.0, 261.63, 440.0, 659.0, 880.0}) {
    PitchDetector d;
    d.prepare(kSr);
    auto x = sine(f, 0.5, 9600);
    d.push(x.data(), static_cast<int>(x.size()));
    PitchResult r = d.latest();
    CHECK(r.valid);
    CHECK(std::fabs(centsOff(r.hz, f)) < 10.0);
    CHECK(r.clarity > 0.9f);
  }
}

TEST(pitch_detector_sawtooth_110) {
  std::vector<float> x(9600);
  for (int i = 0; i < 9600; ++i) x[i] = 0.4f * static_cast<float>(2.0 * std::fmod(110.0 * i / kSr, 1.0) - 1.0);
  PitchDetector d;
  d.prepare(kSr);
  d.push(x.data(), 9600);
  CHECK(d.latest().valid);
  CHECK(std::fabs(centsOff(d.latest().hz, 110.0)) < 10.0);
}

TEST(pitch_detector_streaming_chunks_match_and_noise_is_invalid) {
  auto x = sine(300.0, 0.5, 9600);
  PitchDetector d;
  d.prepare(kSr);
  for (size_t i = 0; i < x.size(); i += 37) d.push(x.data() + i, static_cast<int>(std::min<size_t>(37, x.size() - i)));
  CHECK(d.latest().valid);
  CHECK(std::fabs(centsOff(d.latest().hz, 300.0)) < 10.0);
  auto w = gaussNoise(0.3, 48000);
  auto fr = PitchDetector::track(w.data(), w.size(), kSr);
  int valid = 0;
  for (auto& f : fr) valid += f.hz > 0;
  CHECK(!fr.empty());
  CHECK(valid <= static_cast<int>(fr.size()) / 50);  // essentially never "voiced"
  std::vector<float> silence(9600, 0.0f);
  d.reset();
  d.push(silence.data(), 9600);
  CHECK(!d.latest().valid);
}

TEST(pitch_track_glide_is_monotonic) {
  const int n = 48000;  // 1 s, exponential glide 100 -> 400 Hz
  std::vector<float> x(n);
  double ph = 0.0;
  for (int i = 0; i < n; ++i) {
    const double f = 100.0 * std::pow(4.0, double(i) / n);
    ph += 2.0 * kPi * f / kSr;
    x[i] = 0.5f * static_cast<float>(std::sin(ph));
  }
  auto fr = PitchDetector::track(x.data(), x.size(), kSr);
  std::vector<double> hz;
  for (auto& f : fr) if (f.hz > 0) hz.push_back(f.hz);
  CHECK(hz.size() > fr.size() * 8 / 10);
  bool mono = true;
  for (size_t i = 1; i < hz.size(); ++i) if (hz[i] < hz[i - 1] * 0.995) mono = false;
  CHECK(mono);
  CHECK(hz.front() < 130.0);
  CHECK(hz.back() > 330.0);
}

TEST(music_helpers) {
  CHECK_NEAR(hzToMidi(440.0), 69.0, 1e-9);
  CHECK_NEAR(midiToHz(60.0), 261.6256, 1e-3);
  CHECK_NEAR(centsBetween(440.0, 440.0 * std::pow(2.0, 1.0 / 12.0)), 100.0, 1e-6);
  CHECK(noteName(69) == "A4");
  CHECK(noteName(49) == "C#3");
  CHECK(noteName(60) == "C4");
  CHECK(nearestScaleNote(69.53, 0, AutotuneScale::Major) == 69);   // A in C major
  CHECK(nearestScaleNote(70.4, 0, AutotuneScale::Major) == 71);    // A# is not in C major -> B
  CHECK(nearestScaleNote(70.4, 0, AutotuneScale::Chromatic) == 70);
  CHECK(nearestScaleNote(64.1, 9, AutotuneScale::Minor) == 64);    // E in A minor
  CHECK(stepInScale(60, 0, AutotuneScale::Major, 2) == 64);        // third above C
  CHECK(stepInScale(60, 0, AutotuneScale::Major, -1) == 59);
  CHECK(stepInScale(60, 0, AutotuneScale::Chromatic, 4) == 67);    // chromatic harmony uses major
}

TEST(pitch_shifter_inactive_is_exact_delay_and_toggle_keeps_latency) {
  PitchShifter ps;
  ps.prepare(kSr, 512);
  const int L = ps.latencySamples();
  CHECK(L > 400 && L <= 2400);  // low-latency configuration: ~25 ms
  std::vector<float> x(L + 4000, 0.0f);
  x.resize(L + 8000, 0.0f);
  x[3000] = 1.0f;  // after the 10 ms delay-crossfade has settled
  std::vector<float> y(x.size());
  for (size_t i = 0; i < x.size(); i += 100) ps.process(x.data() + i, y.data() + i, int(std::min<size_t>(100, x.size() - i)), false, true);
  CHECK(y[3000 + L] == 1.0f);
  ps.reset();
  for (size_t i = 0; i < x.size(); i += 100) ps.process(x.data() + i, y.data() + i, int(std::min<size_t>(100, x.size() - i)), false, false);
  CHECK(y[3000] == 1.0f);  // not delayed: zero latency
  // active at 0 semitones: the sine comes out at the same delay (phase aligned within a few samples)
  ps.reset();
  ps.setTransposeSemitones(0.0f);
  auto s = sine(220.0, 0.5, 48000);
  std::vector<float> o(s.size());
  for (size_t i = 0; i < s.size(); i += 128) ps.process(s.data() + i, o.data() + i, int(std::min<size_t>(128, s.size() - i)), true, true);
  double best = 1e9; int bestLag = 0;
  for (int lag = L - 40; lag <= L + 40; ++lag) {
    double e = 0;
    for (int i = 30000; i < 40000; ++i) { const double d = o[i] - s[i - lag]; e += d * d; }
    if (e < best) { best = e; bestLag = lag; }
  }
  CHECK(std::abs(bestLag - L) <= 4);
  CHECK(best / 10000.0 < 0.5 * 0.5 * 0.01);  // error < -20 dB re signal power
}

TEST(pitch_shifter_plus_12_semitones_gives_440) {
  PitchShifter ps;
  ps.prepare(kSr, 480);
  ps.setTransposeSemitones(12.0f);
  auto s = sine(220.0, 0.5, 96000);
  std::vector<float> o(s.size());
  for (size_t i = 0; i < s.size(); i += 480) ps.process(s.data() + i, o.data() + i, 480, true, true);
  CHECK_NEAR(medianHz(o, 1.2, 1.9), 440.0, 5.0);
  ps.reset();
  ps.setTransposeSemitones(-12.0f);
  for (size_t i = 0; i < s.size(); i += 480) ps.process(s.data() + i, o.data() + i, 480, true, true);
  CHECK_NEAR(medianHz(o, 1.2, 1.9), 110.0, 3.0);
}
