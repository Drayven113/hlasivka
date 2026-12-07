#include "hlas/dsp/compressor.h"

#include <cmath>

#include "hlas/dsp/util.h"

namespace hlas {

void Compressor::prepare(double sampleRate, int) {
  sr_ = sampleRate;
  setAttackMs(attackMs_); setReleaseMs(releaseMs_);
  rmsCoef_ = msToCoef(5.0f, sr_);
  reset();
}
void Compressor::reset() { meanSq_ = 0.0f; grDb_ = 0.0f; }
void Compressor::setAttackMs(float ms) { attackMs_ = ms; attackCoef_ = msToCoef(ms, sr_); }
void Compressor::setReleaseMs(float ms) { releaseMs_ = ms; releaseCoef_ = msToCoef(ms, sr_); }

void Compressor::process(float* data, int n) {
  const float invR = 1.0f / ratio_;
  for (int i = 0; i < n; ++i) {
    const float x = data[i];
    meanSq_ = x * x + rmsCoef_ * (meanSq_ - x * x);
    const float levelDb = gainToDb(std::sqrt(2.0f * meanSq_));  // sine -> its peak level
    // Soft-knee static curve (Giannoulis et al.): returns output level in dB.
    const float over = levelDb - thresholdDb_;
    float outDb = levelDb;
    if (2.0f * over > kneeDb_) outDb = thresholdDb_ + over * invR;
    else if (2.0f * over > -kneeDb_) {
      const float t = over + kneeDb_ * 0.5f;
      outDb = levelDb + (invR - 1.0f) * t * t / (2.0f * kneeDb_);
    }
    const float targetGr = levelDb - outDb;  // >= 0
    const float c = targetGr > grDb_ ? attackCoef_ : releaseCoef_;
    grDb_ = targetGr + c * (grDb_ - targetGr);
    data[i] = x * dbToGain(makeupDb_ - grDb_);
  }
}

}  // namespace hlas
