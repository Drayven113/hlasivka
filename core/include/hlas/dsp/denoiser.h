// RNNoise wrapper (48 kHz only). Any block size works: audio goes through frame FIFOs, latency 480 samples.
// At other sample rates the block is inactive: audio passes untouched, latency 0.
#pragma once
#include <atomic>
#include <vector>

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

  void setAmount(float a) { amount_ = a < 0.0f ? 0.0f : (a > 1.0f ? 1.0f : a); }  // wet/dry, 0..1
  bool active() const { return active_; }
  int latencySamples() const { return active_ ? kFrame : 0; }
  float vadProbability() const { return vad_.load(std::memory_order_relaxed); }

 private:
  void processFrame();
  DenoiseState* st_ = nullptr;
  bool active_ = false;
  float amount_ = 1.0f;
  std::atomic<float> vad_{0.0f};
  std::vector<float> in_;       // kFrame, pending input (raw scale)
  std::vector<float> wet_;      // kFrame scratch
  std::vector<float> ring_;     // output FIFO, power-of-two capacity
  int inCount_ = 0, rHead_ = 0, rTail_ = 0, rMask_ = 0;
};

}  // namespace hlas
