#include "hlas/dsp/deesser.h"

#include <cmath>

#include "hlas/dsp/util.h"

namespace hlas {

void DeEsser::prepare(double sampleRate, int maxBlock) {
  sr_ = sampleRate;
  band_.prepare(sampleRate, maxBlock);
  updateBand();
  detRelCoef_ = msToCoef(8.0f, sr_);
  attackCoef_ = msToCoef(1.0f, sr_);
  releaseCoef_ = msToCoef(40.0f, sr_);
  reset();
}
void DeEsser::updateBand() { band_.setBandpass(centerHz_, 1.0); }
void DeEsser::reset() { band_.reset(); env_ = 0.0f; grDb_ = 0.0f; }

void DeEsser::process(float* data, int n) {
  for (int i = 0; i < n; ++i) {
    const float x = data[i];
    const float b = band_.processSample(x);
    const float a = std::fabs(b);
    env_ = a > env_ ? a : a + detRelCoef_ * (env_ - a);
    float target = gainToDb(env_) - thresholdDb_;  // hold the band at threshold, up to maxReduction
    target = target < 0.0f ? 0.0f : (target > maxReductionDb_ ? maxReductionDb_ : target);
    const float c = target > grDb_ ? attackCoef_ : releaseCoef_;
    grDb_ = target + c * (grDb_ - target);
    data[i] = x - (1.0f - dbToGain(-grDb_)) * b;
  }
}

}  // namespace hlas
