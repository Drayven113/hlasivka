// Small shared DSP helpers (header only, real-time safe).
#pragma once
#include <cmath>

namespace hlas {

inline float dbToGain(float db) { return std::pow(10.0f, db * 0.05f); }
inline float gainToDb(float g) { return 20.0f * std::log10(g > 1e-9f ? g : 1e-9f); }

// One-pole smoothing coefficient for a time constant in ms (y = target + c * (y - target)).
// ms <= 0 gives 0 (instant).
inline float msToCoef(float ms, double sampleRate) {
  if (ms <= 0.0f) return 0.0f;
  return std::exp(-1.0f / (ms * 0.001f * static_cast<float>(sampleRate)));
}

// Parameter smoother: call setTarget() from anywhere on the audio thread, next() once per sample.
class Smoothed {
 public:
  void prepare(double sampleRate, float ms) { coef_ = msToCoef(ms, sampleRate); }
  void reset(float v) { cur_ = target_ = v; }
  void setTarget(float v) { target_ = v; }
  float target() const { return target_; }
  float next() { cur_ = target_ + coef_ * (cur_ - target_); return cur_; }

 private:
  float coef_ = 0.0f, cur_ = 0.0f, target_ = 0.0f;
};

}  // namespace hlas
