// 8-line feedback delay network (Householder mixing), per-line damping, pre-delay, 200 Hz input high-pass and
// 8 kHz output low-pass. Quality helpers: 4 input allpass diffusers (smear the click), 5 early-reflection taps off
// the pre-delay line, and a slow sub-millisecond delay modulation per line (removes the metallic ringing). Mono in/out (one signed output tap over all 8 lines). No latency. The tail is kept
// ringing out when switched off (mix ramps to 0 in 50 ms, then the network stops and is cleared).
#pragma once
#include <vector>

#include "hlas/dsp/biquad.h"
#include "hlas/params.h"

namespace hlas {

class Reverb {
 public:
  void prepare(double sampleRate, int maxBlock);
  void reset();
  void setParams(const EffectsParams::Reverb& p);
  void process(float* data, int n);

 private:
  static constexpr int kLines = 8;
  void layout();
  EffectsParams::Reverb p_;
  double sr_ = 48000.0;
  std::vector<float> line_[kLines], pre_;
  int len_[kLines] = {}, pos_[kLines] = {}, prePos_ = 0, preLen_ = 0;
  float g_[kLines] = {}, lp_[kLines] = {}, damp_ = 0.3f, mixCur_ = 0.0f, mixStep_ = 0.0f;
  bool laidOut_ = false, dirty_ = false;
  ReverbType layoutType_ = ReverbType::Room;
  Biquad hp_, lp8_;
  static constexpr int kAp = 4;
  std::vector<float> ap_[kAp];
  int apLen_[kAp] = {}, apPos_[kAp] = {};
  double lfo_[kLines] = {};
  float erGain_ = 0.5f;
};

}  // namespace hlas
