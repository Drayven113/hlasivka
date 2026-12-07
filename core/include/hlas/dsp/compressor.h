// Feed-forward compressor, RMS-ish detector scaled so a sine reads as its peak level.
#pragma once

namespace hlas {

class Compressor {
 public:
  void prepare(double sampleRate, int maxBlock);
  void reset();
  void process(float* data, int n);

  void setThresholdDb(float db) { thresholdDb_ = db; }
  void setRatio(float r) { ratio_ = r < 1.0f ? 1.0f : r; }
  void setKneeDb(float db) { kneeDb_ = db < 0.0f ? 0.0f : db; }
  void setAttackMs(float ms);
  void setReleaseMs(float ms);
  void setMakeupDb(float db) { makeupDb_ = db; }

  float gainReductionDb() const { return grDb_; }  // positive = dB of reduction currently applied

 private:
  double sr_ = 48000.0;
  float thresholdDb_ = -20.0f, ratio_ = 3.0f, kneeDb_ = 6.0f, makeupDb_ = 0.0f;
  float attackMs_ = 10.0f, releaseMs_ = 120.0f;
  float attackCoef_ = 0.0f, releaseCoef_ = 0.0f, rmsCoef_ = 0.0f;
  float meanSq_ = 0.0f, grDb_ = 0.0f;
};

}  // namespace hlas
