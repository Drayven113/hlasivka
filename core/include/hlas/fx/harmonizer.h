// Up to two harmony voices, each a PitchShifter. The caller (EffectsRack) supplies the transposition per voice
// (scale-aware interval from the detected note); this class shifts, applies the gain (smoothed, silent while the
// source is unvoiced) and adds the voices to the dry/main signal. All voices share the shifter latency.
#pragma once
#include <vector>

#include "hlas/fx/pitch_shifter.h"
#include "hlas/params.h"

namespace hlas {

class Harmonizer {
 public:
  void prepare(double sampleRate, int maxBlock);
  void reset();
  // Adds the enabled voices to `mix`. `in` is the unshifted rack input; transpose[v] is relative to it.
  void process(const float* in, float* mix, int n, const EffectsParams::Harmonizer& p, const float transpose[2],
               bool voiced);
  int latencySamples() const { return voice_[0].latencySamples(); }

 private:
  PitchShifter voice_[2];
  float gain_[2] = {0.0f, 0.0f};
  std::vector<float> tmp_;
  int maxBlock_ = 0;
  double sr_ = 48000.0, phase_[2] = {0.0, 2.1};  // slow detune wobble per voice so the choir isn't a static copy
};

}  // namespace hlas
