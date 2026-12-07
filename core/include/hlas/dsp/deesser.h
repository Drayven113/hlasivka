// Split-band de-esser: out = x - (1-g) * BP(x). The same band-pass feeds the detector, so with g = 1 the
// block is bit-transparent apart from float rounding, and only the sibilance band is ever attenuated.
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
  Biquad band_;
  float centerHz_ = 5500.0f, thresholdDb_ = -30.0f, maxReductionDb_ = 8.0f;
  float detRelCoef_ = 0.0f, attackCoef_ = 0.0f, releaseCoef_ = 0.0f;
  float env_ = 0.0f, grDb_ = 0.0f;
};

}  // namespace hlas
