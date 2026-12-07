// Character effects. Everything is zero-latency and works in place; `amount` is the wet mix, except Bitcrush where
// it sets the crush depth (bits 12 -> 4, sample-rate hold 1 -> 16) at full wet. Demon needs a pitch-shifted copy of
// the input (-7 st, formant -4 st), which EffectsRack provides, delay-aligned with `d`.
#pragma once
#include <vector>

#include "hlas/dsp/biquad.h"
#include "hlas/params.h"

namespace hlas {

class VoiceFx {
 public:
  void prepare(double sampleRate, int maxBlock);
  void reset();
  void setParams(const EffectsParams::VoiceFx& p);
  // d: signal in/out. demonShifted: only read for Demon (may be null otherwise).
  void process(float* d, int n, const float* demonShifted);

 private:
  void configure();
  EffectsParams::VoiceFx p_;
  double sr_ = 48000.0;
  Biquad a_[4], peak_, shelf_;  // band-pass pieces (hp, hp, lp, lp), resonance, demon low shelf
  std::vector<float> comb_;
  int combPos_ = 0, combLen_ = 1, holdCount_ = 0;
  double phase_ = 0.0;
  float held_ = 0.0f;
  unsigned noise_ = 1u;
};

}  // namespace hlas
