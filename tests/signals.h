// Speech-like and calibration test signals (deterministic). Shared by the calibration and engine tests.
#pragma once
#include <cmath>
#include <cstdint>
#include <vector>

#include "dsp_test_util.h"
#include "hlas/dsp/biquad.h"

namespace sig {
using dsptest::kPi;

struct SpeechOpts {
  double seconds = 10.0;
  double peakDb = -12.0;    // absolute sample peak of the voice (before the noise floor is added)
  double noiseDb = -200.0;  // RMS dBFS of the added white noise floor; <= -150 = none
  double f0Lo = 110.0, f0Hi = 140.0;
  double sr = 48000.0;
  uint32_t seed = 7;
};

inline std::vector<float> normalizePeak(std::vector<float> v, double peakDb) {
  double pk = 1e-12;
  for (float x : v) pk = std::fmax(pk, std::fabs(x));
  const double g = std::pow(10.0, peakDb / 20.0) / pk;
  for (auto& x : v) x = static_cast<float>(x * g);
  return v;
}
inline void addNoise(std::vector<float>& v, double noiseDb, uint32_t seed) {
  if (noiseDb <= -150.0) return;
  const auto n = dsptest::gaussNoise(std::pow(10.0, noiseDb / 20.0), static_cast<int>(v.size()), seed);
  for (size_t i = 0; i < v.size(); ++i) v[i] += n[i];
}

// Klatt 2-pole resonator, unity gain at DC.
struct Resonator {
  double a = 1, b = 0, c = 0, y1 = 0, y2 = 0;
  Resonator(double f, double bw, double sr) {
    c = -std::exp(-2 * kPi * bw / sr);
    b = 2 * std::exp(-kPi * bw / sr) * std::cos(2 * kPi * f / sr);
    a = 1 - b - c;
  }
  double operator()(double x) { const double y = a * x + b * y1 + c * y2; y2 = y1; y1 = y; return y; }
};

// Voiced source only: pulse train (f0 between f0Lo and f0Hi, slow drift + 5 Hz vibrato) -> formants
// 500 / 1500 / 2500 Hz (+ a low "chest" shelf), times a syllabic 4 Hz envelope with pauses (every 7th syllable and one 0.6 s pause
// every 4 s). Normalised to peakDb, then the noise floor is added.
inline std::vector<float> speechLike(const SpeechOpts& o) {
  const int n = static_cast<int>(o.seconds * o.sr);
  std::vector<float> v(n);
  Resonator f1(500, 250, o.sr), f2(1500, 300, o.sr), f3(2500, 350, o.sr);
  hlas::Biquad chest;  // +12 dB below ~300 Hz: brings the long-term spectrum close to LTASS (max 250-500 Hz)
  chest.prepare(o.sr, 1);
  chest.setLowShelf(300.0, 12.0, 0.707);
  double ph = 0.0;
  uint32_t s = o.seed;
  int lastSyl = -1;
  double amp = 1.0;
  const double mid = 0.5 * (o.f0Lo + o.f0Hi), dev = 0.5 * (o.f0Hi - o.f0Lo);
  for (int i = 0; i < n; ++i) {
    const double t = i / o.sr;
    const double f0 = mid + (dev - 2.0) * std::sin(2 * kPi * 0.3 * t) + 2.0 * std::sin(2 * kPi * 5.0 * t);
    ph += f0 / o.sr;
    double x = -f0 / o.sr;  // zero-mean pulse train
    if (ph >= 1.0) { ph -= 1.0; x += 1.0; }
    const double y = chest.processSample(static_cast<float>(f3(f2(f1(x)))));
    const int syl = static_cast<int>(t * 4.0);
    if (syl != lastSyl) { lastSyl = syl; s = s * 1664525u + 1013904223u; amp = 0.9 + 0.1 * ((s >> 8) / 16777216.0); }
    const double phase = t * 4.0 - syl, inPause = std::fmod(t, 4.0) > 3.4;
    const double env = (syl % 7 == 6 || inPause) ? 0.0 : amp * std::pow(std::sin(kPi * phase), 0.6);
    v[i] = static_cast<float>(y * env);
  }
  v = normalizePeak(std::move(v), o.peakDb);
  addNoise(v, o.noiseDb, o.seed + 1);
  return v;
}

// In-place peaking EQ (e.g. +6 dB at 200 Hz to fake a boomy mic).
inline void peaking(std::vector<float>& v, double f, double db, double q, double sr = 48000.0) {
  hlas::Biquad b;
  b.prepare(sr, 1);
  b.setPeaking(f, db, q);
  for (auto& x : v) x = b.processSample(x);
}

// Sibilance sentence: every 0.5 s a 0.25 s vowel, then a 0.15 s noise burst band-passed at centreHz (Q 3, two
// sections), burst RMS about the long-term vowel RMS. Plus the noise floor.
inline std::vector<float> sibilance(double seconds, double centreHz, double peakDb, double noiseDb, double sr = 48000.0) {
  SpeechOpts o; o.seconds = seconds; o.peakDb = peakDb; o.sr = sr;
  std::vector<float> vowel = speechLike(o);
  const int n = static_cast<int>(seconds * sr);
  auto burst = dsptest::gaussNoise(1.0, n, 77);
  hlas::Biquad bp[2];
  for (auto& b : bp) { b.prepare(sr, 1); b.setBandpass(centreHz, 3.0); }
  for (auto& x : burst) x = bp[1].processSample(bp[0].processSample(x));
  const double vr = dsptest::rms(vowel, 0, n), br = dsptest::rms(burst, 0, n);
  std::vector<float> v(n, 0.0f);
  for (int i = 0; i < n; ++i) {
    const double c = std::fmod(i / sr, 0.5);
    if (c < 0.25) v[i] = vowel[i] * 1.6f;  // vowel envelope has pauses; keep it audible
    else if (c >= 0.28 && c < 0.43) {
      const double w = std::sin(kPi * (c - 0.28) / 0.15);
      v[i] = static_cast<float>(burst[i] * (vr / br) * w);
    }
  }
  v = normalizePeak(std::move(v), peakDb);
  addNoise(v, noiseDb, 99);
  return v;
}

// "pa ta ka": every 0.6 s a 60 Hz thump (25 ms decay) then a 0.25 s vowel.
inline std::vector<float> plosives(double seconds, double peakDb, double noiseDb, double sr = 48000.0) {
  SpeechOpts o; o.seconds = seconds; o.peakDb = peakDb - 8.0; o.sr = sr;
  std::vector<float> vowel = speechLike(o);
  const int n = static_cast<int>(seconds * sr);
  std::vector<float> v(n, 0.0f);
  const double popAmp = std::pow(10.0, peakDb / 20.0);
  for (int i = 0; i < n; ++i) {
    const double c = std::fmod(i / sr, 0.6);
    if (c < 0.08) v[i] += static_cast<float>(popAmp * std::exp(-c / 0.025) * std::sin(2 * kPi * 60.0 * c));
    if (c >= 0.05 && c < 0.3) v[i] += vowel[i];
  }
  addNoise(v, noiseDb, 55);
  return v;
}

// Sung glide: 5-harmonic tone, exponential sweep loHz -> hiHz.
inline std::vector<float> glide(double loHz, double hiHz, double seconds, double peakDb, double noiseDb, double sr = 48000.0) {
  const int n = static_cast<int>(seconds * sr);
  std::vector<float> v(n);
  double ph = 0.0;
  for (int i = 0; i < n; ++i) {
    const double f = loHz * std::pow(hiHz / loHz, static_cast<double>(i) / n);
    ph += f / sr;
    double y = 0.0;
    for (int h = 1; h <= 5; ++h) y += std::sin(2 * kPi * h * ph) / h;
    v[i] = static_cast<float>(y);
  }
  v = normalizePeak(std::move(v), peakDb);
  addNoise(v, noiseDb, 31);
  return v;
}

}  // namespace sig
