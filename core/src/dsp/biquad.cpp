#include "hlas/dsp/biquad.h"

#include <algorithm>
#include <cmath>
#include <complex>

namespace hlas {
namespace {
constexpr double kPi = 3.14159265358979323846;
}

void Biquad::prepare(double sampleRate, int) { sr_ = sampleRate; reset(); }

void Biquad::process(float* data, int n) {
  for (int i = 0; i < n; ++i) data[i] = processSample(data[i]);
}

void Biquad::set(double b0, double b1, double b2, double a0, double a1, double a2) {
  b0_ = b0 / a0; b1_ = b1 / a0; b2_ = b2 / a0; a1_ = a1 / a0; a2_ = a2 / a0;
}

#define HLAS_BQ_COMMON(f, q)                                                       \
  f = std::clamp(f, 1.0, sr_ * 0.49);                                              \
  q = std::max(q, 0.05);                                                           \
  const double w0 = 2.0 * kPi * f / sr_, cw = std::cos(w0), sw = std::sin(w0);     \
  const double alpha = sw / (2.0 * q);

void Biquad::setLowpass(double f, double q) {
  HLAS_BQ_COMMON(f, q)
  set((1 - cw) / 2, 1 - cw, (1 - cw) / 2, 1 + alpha, -2 * cw, 1 - alpha);
}
void Biquad::setHighpass(double f, double q) {
  HLAS_BQ_COMMON(f, q)
  set((1 + cw) / 2, -(1 + cw), (1 + cw) / 2, 1 + alpha, -2 * cw, 1 - alpha);
}
void Biquad::setBandpass(double f, double q) {
  HLAS_BQ_COMMON(f, q)
  set(alpha, 0, -alpha, 1 + alpha, -2 * cw, 1 - alpha);
}
void Biquad::setNotch(double f, double q) {
  HLAS_BQ_COMMON(f, q)
  set(1, -2 * cw, 1, 1 + alpha, -2 * cw, 1 - alpha);
}
void Biquad::setPeaking(double f, double gainDb, double q) {
  HLAS_BQ_COMMON(f, q)
  const double A = std::pow(10.0, gainDb / 40.0);
  set(1 + alpha * A, -2 * cw, 1 - alpha * A, 1 + alpha / A, -2 * cw, 1 - alpha / A);
}
void Biquad::setLowShelf(double f, double gainDb, double q) {
  HLAS_BQ_COMMON(f, q)
  const double A = std::pow(10.0, gainDb / 40.0), b = 2 * std::sqrt(A) * alpha;
  set(A * ((A + 1) - (A - 1) * cw + b), 2 * A * ((A - 1) - (A + 1) * cw), A * ((A + 1) - (A - 1) * cw - b),
      (A + 1) + (A - 1) * cw + b, -2 * ((A - 1) + (A + 1) * cw), (A + 1) + (A - 1) * cw - b);
}
void Biquad::setHighShelf(double f, double gainDb, double q) {
  HLAS_BQ_COMMON(f, q)
  const double A = std::pow(10.0, gainDb / 40.0), b = 2 * std::sqrt(A) * alpha;
  set(A * ((A + 1) + (A - 1) * cw + b), -2 * A * ((A - 1) + (A + 1) * cw), A * ((A + 1) + (A - 1) * cw - b),
      (A + 1) - (A - 1) * cw + b, 2 * ((A - 1) - (A + 1) * cw), (A + 1) - (A - 1) * cw - b);
}
#undef HLAS_BQ_COMMON

double Biquad::magnitudeDb(double freq) const {
  const std::complex<double> z1 = std::polar(1.0, -2.0 * kPi * freq / sr_), z2 = z1 * z1;
  const auto h = (b0_ + b1_ * z1 + b2_ * z2) / (1.0 + a1_ * z1 + a2_ * z2);
  return 20.0 * std::log10(std::max(std::abs(h), 1e-12));
}

}  // namespace hlas
