// Downward expander ("gate"): below threshold the level is expanded by `ratio`, attenuation capped at `range`.
#pragma once

namespace hlas {

class Gate {
 public:
  void prepare(double sampleRate, int maxBlock);
  void reset();
  void process(float* data, int n);

  void setThresholdDb(float db) { thresholdDb_ = db; }
  void setRangeDb(float db) { rangeDb_ = db < 0.0f ? db : -db; }  // max attenuation, stored negative
  void setAttackMs(float ms);
  void setHoldMs(float ms);
  void setReleaseMs(float ms);
  void setRatio(float r) { ratio_ = r < 1.0f ? 1.0f : r; }

  bool isOpen() const { return open_; }
  float currentGainDb() const { return gainDb_; }  // <= 0

 private:
  double sr_ = 48000.0;
  float thresholdDb_ = -50.0f, rangeDb_ = -30.0f, ratio_ = 4.0f;
  float attackMs_ = 1.0f, holdMs_ = 50.0f, releaseMs_ = 150.0f;
  float attackCoef_ = 0.0f, releaseCoef_ = 0.0f, detRelCoef_ = 0.0f;
  int holdSamples_ = 0, holdCount_ = 0;
  float env_ = 0.0f, gainDb_ = 0.0f;
  bool open_ = true;
};

}  // namespace hlas
