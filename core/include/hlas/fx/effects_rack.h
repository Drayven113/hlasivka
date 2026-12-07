// Effects stage placeholder (pitch, autotune, harmonizer, reverb, voice FX). Task 4 implements it in place.
#pragma once
#include "hlas/params.h"

namespace hlas {

class EffectsRack {
 public:
  void prepare(double /*sampleRate*/, int /*maxBlock*/) {}
  void reset() {}
  void setParams(const EffectsParams&) {}
  void process(float* /*data*/, int /*n*/) {}
  int latencySamples() const { return 0; }
};

}  // namespace hlas
