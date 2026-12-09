// Autotune controller: pitch detector (frame 1024, hop 128) -> scale-snapped target (35 cent hysteresis) ->
// correction in semitones, smoothed by retuneMs (0 = instant) and scaled by amount. It does not touch audio:
// EffectsRack feeds `correctionSemitones()` into its pitch shifter (so autotune + pitch share one shifter).
// With no voiced pitch the correction glides to 0 (30 ms).
#pragma once
#include "hlas/analysis/pitch_detector.h"
#include "hlas/params.h"

namespace hlas {

class Autotune {
 public:
  void prepare(double sampleRate);
  void reset();
  void setParams(const EffectsParams::Autotune& p) { p_ = p; }
  void analyze(const float* in, int n);  // call once per block, before reading the results

  float correctionSemitones() const { return corr_; }
  bool voiced() const { return voiced_; }
  float detectedMidi() const { return detMidi_; }  // fractional, 0 when unvoiced
  int targetMidi() const { return target_; }
  float detectedCents() const { return voiced_ ? (detMidi_ - static_cast<float>(target_)) * 100.0f : 0.0f; }

 private:
  PitchDetector det_;
  EffectsParams::Autotune p_;
  double sr_ = 48000.0;
  bool voiced_ = false, hasTarget_ = false;
  float detMidi_ = 0.0f, corr_ = 0.0f;
  int target_ = 0, unvoicedSamples_ = 0;
  float hist_[5] = {};  // last detections: the median kills single-frame octave/glitch jumps
  int histN_ = 0;
};

}  // namespace hlas
