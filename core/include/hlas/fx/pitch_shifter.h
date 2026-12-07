// Mono pitch shifter on signalsmith-stretch, configured for low latency (block 25 ms, interval block/4), equal
// in/out length per block. The wet signal is delayed by latencySamples() (L). process() takes two switches:
//  - active:  run the shifter (warm-up of L samples, then a 10 ms crossfade to the shifted signal);
//  - delayed: the non-shifted output is the input delayed by L (to stay aligned with shifted paths); when false it
//             is the undelayed input (zero latency). Changing it crossfades over 10 ms.
// Callers must pass delayed=true whenever active is true or any parallel shifted path is audible.
#pragma once
#include <memory>
#include <vector>

namespace hlas {

class PitchShifter {
 public:
  PitchShifter();
  ~PitchShifter();
  PitchShifter(const PitchShifter&) = delete;
  PitchShifter& operator=(const PitchShifter&) = delete;

  void prepare(double sampleRate, int maxBlock);  // allocates
  void reset();
  void setTransposeSemitones(float st) { semis_ = st; }
  void setFormantSemitones(float st) { formantSemis_ = st; }
  void setWetOnly(bool b) { wetOnly_ = b; }  // true: the inactive/warm-up output is silence instead of delayed dry
  bool running() const { return running_; }
  void setPreserveFormant(bool b) { preserve_ = b; }  // true: formants stay put while the pitch moves
  int latencySamples() const { return latency_; }
  // in may alias out. n may be anything; the block is chunked internally to maxBlock.
  void process(const float* in, float* out, int n, bool active, bool delayed);

 private:
  void processChunk(const float* in, float* out, int n, bool active, bool delayed);
  struct Impl;
  std::unique_ptr<Impl> impl_;
  std::vector<float> hist_, wet_, inBuf_;
  int histMask_ = 0, histPos_ = 0, latency_ = 0, maxBlock_ = 0, warm_ = 0;
  bool running_ = false;
  float fade_ = 0.0f, delayFade_ = 0.0f, fadeStep_ = 0.0f;
  float semis_ = 0.0f, formantSemis_ = 0.0f;
  bool preserve_ = true, wetOnly_ = false;
};

}  // namespace hlas
