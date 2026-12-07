// Synthetic-signal helpers shared by the DSP tests.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <vector>

namespace dsptest {
constexpr double kPi = 3.14159265358979323846;
constexpr double kSr = 48000.0;
constexpr int kMaxBlock = 96000;  // largest single process() call any test makes

inline std::vector<float> sine(double f, double amp, int n, double sr = kSr) {
  std::vector<float> v(n);
  for (int i = 0; i < n; ++i) v[i] = static_cast<float>(amp * std::sin(2.0 * kPi * f * i / sr));
  return v;
}
// Uniform white noise with the requested RMS (deterministic LCG).
inline std::vector<float> noise(double rmsAmp, int n, uint32_t seed = 12345) {
  std::vector<float> v(n);
  const double a = rmsAmp * std::sqrt(3.0);
  for (auto& x : v) {
    seed = seed * 1664525u + 1013904223u;
    x = static_cast<float>(a * ((seed >> 8) / 8388608.0 - 1.0));
  }
  return v;
}
// Gaussian white noise (Box-Muller over the LCG), exact RMS = rmsAmp in expectation.
inline std::vector<float> gaussNoise(double rmsAmp, int n, uint32_t seed = 4242) {
  auto u = noise(1.0, 2 * n + 2, seed);  // uniform in +-sqrt(3)
  std::vector<float> v(n);
  for (int i = 0; i < n; ++i) {
    const double a = (u[2 * i] / std::sqrt(3.0) + 1.0) * 0.5 * 0.999998 + 1e-6, b = (u[2 * i + 1] / std::sqrt(3.0) + 1.0) * 0.5;
    v[i] = static_cast<float>(rmsAmp * std::sqrt(-2.0 * std::log(a)) * std::cos(2.0 * kPi * b));
  }
  return v;
}
// Pink-ish (1/f) noise, Paul Kellet filter over white noise, normalised to the requested RMS.
inline std::vector<float> pinkNoise(double rmsAmp, int n, uint32_t seed = 999) {
  auto w = noise(1.0, n, seed);
  double b0 = 0, b1 = 0, b2 = 0, e = 0;
  for (auto& x : w) {
    const double in = x;
    b0 = 0.99765 * b0 + in * 0.0990460; b1 = 0.96300 * b1 + in * 0.2965164; b2 = 0.57000 * b2 + in * 1.0526913;
    x = static_cast<float>(b0 + b1 + b2 + in * 0.1848);
    e += double(x) * x;
  }
  const double g = rmsAmp / std::sqrt(e / n);
  for (auto& x : w) x = static_cast<float>(x * g);
  return w;
}
inline double db(double lin) { return 20.0 * std::log10(lin > 1e-12 ? lin : 1e-12); }
inline double rms(const std::vector<float>& v, int from, int to) {
  double s = 0; for (int i = from; i < to; ++i) s += double(v[i]) * v[i];
  return std::sqrt(s / (to - from));
}
inline double rmsDb(const std::vector<float>& v, int from, int to) { return db(rms(v, from, to)); }
inline double peak(const std::vector<float>& v, int from, int to) {
  double p = 0; for (int i = from; i < to; ++i) p = std::fmax(p, std::fabs(v[i])); return p;
}
// Run a block over x in chunks of `chunk` samples (in place).
template <class B> void run(B& b, std::vector<float>& x, int chunk) {
  for (size_t i = 0; i < x.size(); i += chunk) b.process(x.data() + i, int(std::min<size_t>(chunk, x.size() - i)));
}
// Level in dB of the single frequency f (Goertzel-free projection onto sin/cos), amplitude-normalised.
inline double toneDb(const std::vector<float>& v, double f, int from, int to, double sr = kSr) {
  double c = 0, s = 0;
  for (int i = from; i < to; ++i) { const double w = 2 * kPi * f * i / sr; c += v[i] * std::cos(w); s += v[i] * std::sin(w); }
  return db(2.0 * std::sqrt(c * c + s * s) / (to - from));
}
}  // namespace dsptest
