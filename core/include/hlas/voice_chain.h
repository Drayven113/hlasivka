// Broadcast voice chain (mono float): input gain -> gate -> denoise -> de-plosive -> EQ -> de-esser -> comp ->
// saturation -> effects -> limiter -> output gain. MonitorChain is the low-latency headphone path.
// Threading: setParams()/process() on the audio thread only. prepare()/reset()/denoiser() on a control thread
// while audio is stopped (they allocate). Meters are atomics, readable from any thread.
#pragma once
#include <atomic>
#include <vector>

#include "hlas/dsp/compressor.h"
#include "hlas/dsp/deesser.h"
#include "hlas/dsp/denoiser.h"
#include "hlas/dsp/deplosive.h"
#include "hlas/dsp/leveler.h"
#include "hlas/dsp/gate.h"
#include "hlas/dsp/limiter.h"
#include "hlas/dsp/loudness_meter.h"
#include "hlas/dsp/parametric_eq.h"
#include "hlas/dsp/saturation.h"
#include "hlas/fx/effects_rack.h"
#include "hlas/params.h"

namespace hlas {

struct ChainMeters {
  std::atomic<float> inputPeakDb{-120.0f}, inputRmsDb{-120.0f};  // raw input (before input gain), peak decays ~300 ms
  std::atomic<bool> gateOpen{true};
  std::atomic<float> gateGainDb{0.0f}, denoiseVad{0.0f}, levelerGainDb{0.0f}, deesserReductionDb{0.0f}, compGainReductionDb{0.0f},
      limiterReductionDb{0.0f}, outputPeakDb{-120.0f}, outputMomentaryLufs{-120.0f}, outputShortTermLufs{-120.0f};
};

class VoiceChain {
 public:
  VoiceChain() = default;
  VoiceChain(const VoiceChain&) = delete;
  VoiceChain& operator=(const VoiceChain&) = delete;

  void prepare(double sampleRate, int maxBlock);
  void reset();  // clears all state (allocates inside RNNoise / libebur128)
  void setParams(const ChainParams& p);  // cheap; only touches blocks whose section changed
  void process(float* data, int n);  // in place; any n >= 0
  int latencySamples() const;

  // A/B: plain bypass, delay-compensated (output = input delayed by latencySamples()), short crossfade.
  void setBypassAll(bool b) { bypass_.store(b, std::memory_order_relaxed); }
  bool bypassAll() const { return bypass_.load(std::memory_order_relaxed); }

  Denoiser& denoiser() { return denoiser_; }  // control thread: learnProfile / setProfile
  ChainMeters meters;
  const EffectsMeters& effectsMeters() const { return effects_.meters; }  // detected pitch for the tuner UI

 private:
  void processChunk(float* data, int n);
  void applyAll();

  double sr_ = 48000.0;
  int maxBlock_ = 0;
  ChainParams cur_{}, want_{};
  bool applied_ = false;

  Gate gate_;
  Denoiser denoiser_;
  DePlosive deplosive_;
  Leveler leveler_;
  ParametricEq eq_;
  DeEsser deesser_;
  Compressor comp_;
  Saturation sat_;
  EffectsRack effects_;
  Limiter limiter_;
  LoudnessMeter loudness_;
  float inGain_ = 1.0f, outGain_ = 1.0f;

  std::atomic<bool> bypass_{false};
  float bypassMix_ = 0.0f, bypassStep_ = 0.0f;
  std::vector<float> dry_;  // ring (power of two) of sanitised input for the delay-compensated bypass
  int dryMask_ = 0, dryPos_ = 0;
  int delayOld_ = 0, delayNew_ = 0;  // bypass delay; changes crossfade over 10 ms when the chain latency changes
  float delayMix_ = 1.0f;

  float peakIn_ = 0.0f, peakOut_ = 0.0f, msIn_ = 0.0f, peakDecay_ = 0.0f, msCoef_ = 0.0f;
  int lufsCount_ = 0;
};

// Low-latency monitor path: input gain -> gate -> EQ -> comp -> limiter (0.5 ms lookahead), same ChainParams.
class MonitorChain {
 public:
  void prepare(double sampleRate, int maxBlock);
  void reset();
  void setParams(const ChainParams& p);
  void process(float* data, int n);
  int latencySamples() const { return limiter_.latencySamples(); }

 private:
  void processChunk(float* data, int n);
  int maxBlock_ = 0;
  ChainParams cur_{};
  bool applied_ = false;
  Gate gate_;
  ParametricEq eq_;
  Compressor comp_;
  Limiter limiter_;
  float inGain_ = 1.0f;
};

}  // namespace hlas
