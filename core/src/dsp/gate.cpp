#include "hlas/dsp/gate.h"

#include <cmath>

#include "hlas/dsp/util.h"

namespace hlas {

void Gate::prepare(double sampleRate, int) {
  sr_ = sampleRate;
  setAttackMs(attackMs_); setHoldMs(holdMs_); setReleaseMs(releaseMs_);
  detRelCoef_ = msToCoef(5.0f, sr_);
  reset();
}
void Gate::reset() { env_ = 0.0f; gainDb_ = 0.0f; holdCount_ = 0; open_ = true; }
void Gate::setAttackMs(float ms) { attackMs_ = ms; attackCoef_ = msToCoef(ms, sr_); }
void Gate::setReleaseMs(float ms) { releaseMs_ = ms; releaseCoef_ = msToCoef(ms, sr_); }
void Gate::setHoldMs(float ms) { holdMs_ = ms; holdSamples_ = static_cast<int>(ms * 0.001 * sr_); }

void Gate::process(float* data, int n) {
  for (int i = 0; i < n; ++i) {
    const float x = data[i], a = std::fabs(x);
    env_ = a > env_ ? a : a + detRelCoef_ * (env_ - a);  // instant-attack peak follower
    const float levelDb = gainToDb(env_);
    float targetDb;
    if (levelDb >= thresholdDb_) {
      holdCount_ = holdSamples_;
      targetDb = 0.0f;
    } else if (holdCount_ > 0) {
      --holdCount_;
      targetDb = 0.0f;
    } else {
      targetDb = (levelDb - thresholdDb_) * (ratio_ - 1.0f);
      if (targetDb < rangeDb_) targetDb = rangeDb_;
    }
    open_ = targetDb >= 0.0f;
    const float c = targetDb > gainDb_ ? attackCoef_ : releaseCoef_;  // opening = attack
    gainDb_ = targetDb + c * (gainDb_ - targetDb);
    data[i] = x * dbToGain(gainDb_);
  }
}

}  // namespace hlas
