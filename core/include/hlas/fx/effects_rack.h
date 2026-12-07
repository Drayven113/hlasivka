// Effects stage: autotune -> pitch -> harmonizer -> voice FX -> reverb, each only when on.
//
// Latency design (constant, independent of any toggle): the rack ALWAYS delays its signal by the pitch-shifter
// latency L (~0.14 s at 48 kHz). Autotune and Pitch share ONE shifter (transposition = autotune correction +
// pitch semitones), and the harmonizer voices and the Demon voice are parallel shifters on the same input, so
// every audible path has exactly L. A shifter that is off outputs the input delayed by L (see PitchShifter),
// switching on/off crossfades after a warm-up. Reverb and the other voice FX add no latency.
#pragma once
#include <atomic>
#include <vector>

#include "hlas/fx/autotune.h"
#include "hlas/fx/harmonizer.h"
#include "hlas/fx/pitch_shifter.h"
#include "hlas/fx/reverb.h"
#include "hlas/fx/voice_fx.h"
#include "hlas/params.h"

namespace hlas {

// Detected pitch for the UI tuner (written by the audio thread, any thread may read). Only updated while autotune
// or a harmony voice is on.
struct EffectsMeters {
  std::atomic<float> detectedMidi{0.0f}, detectedCents{0.0f};
  std::atomic<bool> voiced{false};
};

class EffectsRack {
 public:
  void prepare(double sampleRate, int maxBlock);  // allocates
  void reset();
  void setParams(const EffectsParams& p);
  void process(float* data, int n);
  int latencySamples() const { return main_.latencySamples(); }

  EffectsMeters meters;

 private:
  void processChunk(float* data, int n);
  EffectsParams cur_;
  int maxBlock_ = 0;
  bool detRunning_ = false;
  PitchShifter main_, demon_;
  Autotune autotune_;
  Harmonizer harmonizer_;
  VoiceFx voiceFx_;
  Reverb reverb_;
  std::vector<float> in_, demonBuf_;
};

}  // namespace hlas
