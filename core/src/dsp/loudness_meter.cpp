#include "hlas/dsp/loudness_meter.h"

#include <ebur128.h>

#include <cmath>

namespace hlas {
namespace {
ebur128_state* S(void* p) { return static_cast<ebur128_state*>(p); }
constexpr double kFloor = -120.0;
double clampLufs(int err, double v) { return (err != EBUR128_SUCCESS || !(v > kFloor)) ? kFloor : v; }
}  // namespace

LoudnessMeter::~LoudnessMeter() { auto* s = S(st_); if (s) ebur128_destroy(&s); }

void LoudnessMeter::prepare(double sampleRate, int, bool dualMono) {
  sr_ = sampleRate; dualMono_ = dualMono;
  if (auto* old = S(st_)) ebur128_destroy(&old);
  auto* s = ebur128_init(1, static_cast<unsigned long>(sampleRate),
                     EBUR128_MODE_M | EBUR128_MODE_S | EBUR128_MODE_I | EBUR128_MODE_TRUE_PEAK |
                         EBUR128_MODE_HISTOGRAM);
  if (s) ebur128_set_channel(s, 0, dualMono ? EBUR128_DUAL_MONO : EBUR128_CENTER);
  st_ = s;
}

// libebur128 has no in-place reset: this re-inits (allocates). Call from a control thread, not process().
void LoudnessMeter::reset() { if (st_) prepare(sr_, 0, dualMono_); }

void LoudnessMeter::process(float* data, int n) {
  if (st_) ebur128_add_frames_float(S(st_), data, static_cast<size_t>(n));
}

double LoudnessMeter::momentaryLufs() const {
  double v = kFloor; if (!st_) return v;
  const int err = ebur128_loudness_momentary(S(st_), &v);
  return clampLufs(err, v);
}
double LoudnessMeter::shortTermLufs() const {
  double v = kFloor; if (!st_) return v;
  const int err = ebur128_loudness_shortterm(S(st_), &v);
  return clampLufs(err, v);
}
double LoudnessMeter::integratedLufs() const {
  double v = kFloor; if (!st_) return v;
  const int err = ebur128_loudness_global(S(st_), &v);
  return clampLufs(err, v);
}
double LoudnessMeter::truePeakDb() const {
  double p = 0.0; if (!st_ || ebur128_true_peak(S(st_), 0, &p) != EBUR128_SUCCESS || p <= 1e-6) return kFloor;
  return 20.0 * std::log10(p);
}

}  // namespace hlas
