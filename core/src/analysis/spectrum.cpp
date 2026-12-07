#include "hlas/analysis/spectrum.h"

#include <cmath>
#include <complex>

namespace hlas {
namespace {
constexpr double kPi = 3.14159265358979323846;

void fft(std::vector<std::complex<double>>& a) {  // in place, radix 2
  const size_t n = a.size();
  for (size_t i = 1, j = 0; i < n; ++i) {
    size_t bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) std::swap(a[i], a[j]);
  }
  for (size_t len = 2; len <= n; len <<= 1) {
    const std::complex<double> wl = std::polar(1.0, -2.0 * kPi / static_cast<double>(len));
    for (size_t i = 0; i < n; i += len) {
      std::complex<double> w = 1.0;
      for (size_t j = 0; j < len / 2; ++j, w *= wl) {
        const auto u = a[i + j], v = a[i + j + len / 2] * w;
        a[i + j] = u + v; a[i + j + len / 2] = u - v;
      }
    }
  }
}
}  // namespace

const std::array<float, kThirdOctaves>& thirdOctaveCenters() {
  static const std::array<float, kThirdOctaves> c = {50,   63,   80,   100,  125,  160,  200,  250,  315,
                                                     400,  500,  630,  800,  1000, 1250, 1600, 2000, 2500,
                                                     3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000};
  return c;
}

void Stft::forEach(const float* x, size_t n, const std::function<void(const float*, size_t, float)>& fn) {
  std::vector<double> win(kFft);
  double wpow = 0.0;
  for (int i = 0; i < kFft; ++i) { win[i] = 0.5 - 0.5 * std::cos(2.0 * kPi * i / kFft); wpow += win[i] * win[i]; }
  const double scale = 1.0 / (static_cast<double>(kFft) * wpow);
  std::vector<std::complex<double>> buf(kFft);
  std::vector<float> power(kBins);
  for (size_t s = 0; s + kFft <= n; s += kHop) {
    double ms = 0.0;
    for (int i = 0; i < kFft; ++i) { ms += double(x[s + i]) * x[s + i]; buf[i] = x[s + i] * win[i]; }
    fft(buf);
    for (int k = 0; k < kBins; ++k) power[k] = static_cast<float>(std::norm(buf[k]) * scale * (k == 0 || k == kBins - 1 ? 1 : 2));
    fn(power.data(), s, static_cast<float>(10.0 * std::log10(ms / kFft + 1e-30)));
  }
}

void ThirdOctaveAnalyzer::add(const float* x, size_t n, const std::function<bool(float)>& keep) {
  const auto& c = thirdOctaveCenters();
  const double binHz = sr_ / Stft::kFft;
  Stft::forEach(x, n, [&](const float* p, size_t, float rmsDb) {
    if (keep && !keep(rmsDb)) return;
    for (int b = 0; b < kThirdOctaves; ++b) {
      const double lo = c[b] * std::pow(2.0, -1.0 / 6.0), hi = c[b] * std::pow(2.0, 1.0 / 6.0);
      for (int k = static_cast<int>(std::ceil(lo / binHz)); k < Stft::kBins && k * binHz < hi; ++k) sum_[b] += p[k];
    }
    ++frames_;
  });
}

std::array<float, kThirdOctaves> ThirdOctaveAnalyzer::bandsDb() const {
  std::array<float, kThirdOctaves> out{};
  for (int b = 0; b < kThirdOctaves; ++b)
    out[b] = frames_ > 0 && sum_[b] > 0.0 ? static_cast<float>(10.0 * std::log10(sum_[b] / frames_)) : -200.0f;
  return out;
}

}  // namespace hlas
