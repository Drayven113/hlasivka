// De-plosive: ducks only the low band (< ~150 Hz) for a short time when a low-frequency burst is much
// stronger than the 300 Hz - 3 kHz speech band. out = HP(x) + g * LP(x) with a Linkwitz-Riley 4th-order
// crossover at 150 Hz (flat magnitude at g = 1, real attenuation of the low band). The static HPF lives in the EQ.
#pragma once
#include "hlas/dsp/biquad.h"

namespace hlas {

class DePlosive {
 public:
  void prepare(double sampleRate, int maxBlock);
  void reset();
  void process(float* data, int n);

  void setThresholdDb(float db) { thresholdDb_ = db; }  // low-band peak level that counts as a pop
  void setMaxReductionDb(float db) { maxReductionDb_ = db < 0.0f ? -db : db; }
  void setHoldMs(float ms) { holdMs_ = ms; holdSamples_ = static_cast<int>(ms * 0.001 * sr_); }

  float reductionDb() const { return grDb_; }  // positive dB

 private:
  double sr_ = 48000.0;
  Biquad low_[2], high_[2], midHp_, midLp_;  // LR4 = two cascaded Butterworth sections each
  float thresholdDb_ = -30.0f, maxReductionDb_ = 20.0f, holdMs_ = 30.0f;
  float lowRelCoef_ = 0.0f, midRelCoef_ = 0.0f, attackCoef_ = 0.0f, releaseCoef_ = 0.0f;
  int holdSamples_ = 0, holdCount_ = 0;
  float lowEnv_ = 0.0f, midEnv_ = 0.0f, grDb_ = 0.0f;
};

}  // namespace hlas
