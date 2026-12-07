#include "hlas/dsp/deesser.h"

#include <cmath>
#include <initializer_list>

#include "hlas/dsp/util.h"

namespace hlas {

void DeEsser::prepare(double sampleRate, int maxBlock) {
  sr_ = sampleRate;
  for (auto* arr : {lo_, hi_, det_})
    for (int i = 0; i < 2; ++i) arr[i].prepare(sampleRate, maxBlock);
  updateBand();
  detRelCoef_ = msToCoef(8.0f, sr_);
  attackCoef_ = msToCoef(1.0f, sr_);
  releaseCoef_ = msToCoef(40.0f, sr_);
  reset();
}
void DeEsser::updateBand() {
  const double fc = 0.75 * centerHz_;
  for (int i = 0; i < 2; ++i) {
    lo_[i].setLowpass(fc, 0.7071);
    hi_[i].setHighpass(fc, 0.7071);
    det_[i].setHighpass(fc, 0.7071);
  }
}
void DeEsser::reset() {
  for (auto* arr : {lo_, hi_, det_})
    for (int i = 0; i < 2; ++i) arr[i].reset();
  env_ = 0.0f; grDb_ = 0.0f;
}

void DeEsser::process(float* data, int n) {
  for (int i = 0; i < n; ++i) {
    const float x = data[i];
    const float lo = lo_[1].processSample(lo_[0].processSample(x));
    const float hi = hi_[1].processSample(hi_[0].processSample(x));
    // Detector: the high band again through one more LR4 high-pass (8th order from the input).
    const float d = det_[1].processSample(det_[0].processSample(hi));
    const float a = std::fabs(d);
    env_ = a > env_ ? a : a + detRelCoef_ * (env_ - a);
    float target = gainToDb(env_) - thresholdDb_;  // hold the band at threshold, up to maxReduction
    target = target < 0.0f ? 0.0f : (target > maxReductionDb_ ? maxReductionDb_ : target);
    const float c = target > grDb_ ? attackCoef_ : releaseCoef_;
    grDb_ = target + c * (grDb_ - target);
    data[i] = lo + dbToGain(-grDb_) * hi;
  }
}

}  // namespace hlas
