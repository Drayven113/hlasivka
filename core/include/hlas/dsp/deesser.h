// Split-band de-esser. A Linkwitz-Riley 4th-order crossover at 0.75 x centre splits the signal:
// out = LP(x) + g * HP(x), so only the high band is attenuated and magnitude is flat at g = 1.
// The detector listens to an extra LR4 high-pass on the high band (8th order overall), so presence
// content (1-3.5 kHz) neither triggers the reduction nor is touched by it.
#pragma once
#include "hlas/dsp/biquad.h"

namespace hlas {

class DeEsser {
 public:
  void prepare(double sampleRate, int maxBlock);
  void reset();
  void process(float* data, int n);

  void setCenterHz(float f) { centerHz_ = f; updateBand(); }
  void setThresholdDb(float db) { thresholdDb_ = db; }
  void setMaxReductionDb(float db) { maxReductionDb_ = db < 0.0f ? -db : db; }

  float reductionDb() const { return grDb_; }  // positive dB

 private:
  void updateBand();
  double sr_ = 48000.0;
  Biquad lo_[2], hi_[2], det_[2];  // LR4 low / high, extra LR4 detector high-pass (2 sections each)
  float centerHz_ = 5500.0f, thresholdDb_ = -30.0f, maxReductionDb_ = 8.0f;
  float detRelCoef_ = 0.0f, attackCoef_ = 0.0f, releaseCoef_ = 0.0f;
  float env_ = 0.0f, grDb_ = 0.0f;
};

}  // namespace hlas
