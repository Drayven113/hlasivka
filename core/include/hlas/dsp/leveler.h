// Voice leveler ("distance compensation"): a slow, voice-only AGC. While the voice detector says someone is talking
// it moves the gain so speech sits at targetDb (RMS); in pauses it holds the gain, so room noise is never pumped up.
// Lean back from the mic and your level comes back up within ~1 s; lean in and it comes down within ~0.3 s.
#pragma once

namespace hlas {

class Leveler {
 public:
  void prepare(double sampleRate);
  void reset();
  // voiceProb: 0..1 for this block (RNNoise VAD), or < 0 to fall back to an energy threshold.
  void process(float* data, int n, float voiceProb);

  void setTargetDb(float db) { targetDb_ = db; }
  void setMaxGainDb(float db) { maxGainDb_ = db < 0.0f ? 0.0f : db; }
  float gainDb() const { return gainDb_; }

 private:
  double sr_ = 48000.0;
  float targetDb_ = -23.0f, maxGainDb_ = 12.0f;
  float ms_ = 0.0f, gainDb_ = 0.0f, gainLin_ = 1.0f;
  float rmsCoef_ = 0.0f;
};

}  // namespace hlas
