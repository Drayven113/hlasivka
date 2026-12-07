// Look-ahead brickwall peak limiter. Sample peaks never exceed the ceiling (float rounding aside).
#pragma once
#include <vector>

namespace hlas {

class Limiter {
 public:
  // Lookahead takes effect on the next prepare().
  void setLookaheadMs(float ms) { lookaheadMs_ = ms; }
  void setCeilingDb(float db);
  void setReleaseMs(float ms);

  void prepare(double sampleRate, int maxBlock);
  void reset();
  void process(float* data, int n);
  int latencySamples() const { return look_; }
  float gainReductionDb() const;  // positive dB, current

 private:
  double sr_ = 48000.0;
  float lookaheadMs_ = 2.0f, releaseMs_ = 80.0f, ceiling_ = 0.8912509f;  // -1 dBFS
  float relCoef_ = 0.0f;
  int look_ = 0, pos_ = 0;
  std::vector<float> delay_, req_, avgBuf_;  // req_: per-sample required gain history (look_+1)
  float env_ = 1.0f, curGain_ = 1.0f;
  double sum_ = 0.0;
};

}  // namespace hlas
