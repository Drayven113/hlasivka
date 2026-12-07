#include "hlas/dsp/deplosive.h"

#include <cmath>

#include "hlas/dsp/util.h"

namespace hlas {

void DePlosive::prepare(double sampleRate, int maxBlock) {
  sr_ = sampleRate;
  for (auto& b : low_) { b.prepare(sr_, maxBlock); b.setLowpass(150.0, 0.7071); }
  for (auto& b : high_) { b.prepare(sr_, maxBlock); b.setHighpass(150.0, 0.7071); }
  midHp_.prepare(sr_, maxBlock); midLp_.prepare(sr_, maxBlock);
  midHp_.setHighpass(300.0, 0.7071);
  midLp_.setLowpass(3000.0, 0.7071);
  lowRelCoef_ = msToCoef(10.0f, sr_);
  midRelCoef_ = msToCoef(20.0f, sr_);
  attackCoef_ = msToCoef(1.0f, sr_);
  releaseCoef_ = msToCoef(15.0f, sr_);
  setHoldMs(holdMs_);
  reset();
}
void DePlosive::reset() {
  for (auto& b : low_) b.reset();
  for (auto& b : high_) b.reset();
  midHp_.reset(); midLp_.reset();
  lowEnv_ = midEnv_ = grDb_ = 0.0f; holdCount_ = 0;
}

void DePlosive::process(float* data, int n) {
  const float thr = dbToGain(thresholdDb_);
  for (int i = 0; i < n; ++i) {
    const float x = data[i];
    const float lo = low_[1].processSample(low_[0].processSample(x));
    const float hi = high_[1].processSample(high_[0].processSample(x));
    const float mid = midLp_.processSample(midHp_.processSample(x));
    const float al = std::fabs(lo), am = std::fabs(mid);
    lowEnv_ = al > lowEnv_ ? al : al + lowRelCoef_ * (lowEnv_ - al);
    midEnv_ = am > midEnv_ ? am : am + midRelCoef_ * (midEnv_ - am);
    // A pop: strong low band AND at least 12 dB above the speech band (voiced bass has mids with it).
    if (lowEnv_ > thr && lowEnv_ > 4.0f * midEnv_) holdCount_ = holdSamples_;
    float target = 0.0f;
    if (holdCount_ > 0) { --holdCount_; target = maxReductionDb_; }
    const float c = target > grDb_ ? attackCoef_ : releaseCoef_;
    grDb_ = target + c * (grDb_ - target);
    data[i] = hi + dbToGain(-grDb_) * lo;
  }
}

}  // namespace hlas
