// Combined denoiser: SpectralNoiseReducer (stationary hiss) -> RNNoise (speech-aware, 48 kHz only).
// Any block size works. Latency = spectral latency + 480 samples. At other sample rates the whole block is
// inactive: audio passes untouched, latency 0.
#pragma once
#include <atomic>
#include <vector>

#include "hlas/dsp/spectral_noise_reducer.h"

struct DenoiseState;

namespace hlas {

class Denoiser {
 public:
  static constexpr int kFrame = 480;

  Denoiser() = default;
  ~Denoiser();
  Denoiser(const Denoiser&) = delete;
  Denoiser& operator=(const Denoiser&) = delete;

  void prepare(double sampleRate, int maxBlock);
  void reset();  // recreates the RNNoise state (allocates): control thread only
  void process(float* data, int n);

  void setAmount(float a);  // wet/dry for both stages, 0..1
  void setSpectralReductionDb(float db) { spectral_.setReductionDb(db); }  // default 18
  // Noise profile passthrough (control thread). See SpectralNoiseReducer.
  bool learnProfile(const float* noise, size_t n) { return spectral_.learnProfile(noise, n); }
  bool setProfile(const std::vector<float>& binPower) { return spectral_.setProfile(binPower); }
  void clearProfile() { spectral_.clearProfile(); }

  bool active() const { return active_; }
  // kFrame of buffering + kFrame of RNNoise's own algorithmic delay + the spectral stage.
  int latencySamples() const { return active_ ? 2 * kFrame + SpectralNoiseReducer::kFft : 0; }
  float vadProbability() const { return vad_.load(std::memory_order_relaxed); }

 private:
  void processFrame();
  SpectralNoiseReducer spectral_;
  DenoiseState* st_ = nullptr;
  bool active_ = false;
  float amount_ = 1.0f, amountCur_ = 1.0f;
  std::atomic<float> vad_{0.0f};
  std::vector<float> in_;       // kFrame, pending input (raw scale)
  std::vector<float> wet_;      // kFrame scratch
  std::vector<float> dryPrev_;  // previous input frame: RNNoise output lags its input by one frame
  std::vector<float> ring_;     // output FIFO, power-of-two capacity
  int inCount_ = 0, rHead_ = 0, rTail_ = 0, rMask_ = 0;
};

}  // namespace hlas
