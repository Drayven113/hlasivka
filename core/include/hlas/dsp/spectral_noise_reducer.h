// STFT spectral noise reducer (512-point FFT, hop 128, sqrt-Hann analysis/synthesis).
// Targets stationary broadband hiss (cheap-mic white noise) that RNNoise barely touches.
// Noise PSD per bin: a learned/set profile if present, otherwise continuous minimum-statistics tracking.
// Gain: decision-directed Wiener with a floor (max attenuation), frequency + temporal smoothing.
// Works at any sample rate. Latency = kFft samples.
#pragma once
#include <atomic>
#include <vector>

namespace hlas {

class SpectralNoiseReducer {
 public:
  static constexpr int kFft = 512;
  static constexpr int kHop = 128;
  static constexpr int kBins = kFft / 2 + 1;

  void prepare(double sampleRate, int maxBlock);
  void reset();  // clears audio state and the tracked estimate (keeps the profile); not a control-thread alloc
  void process(float* data, int n);
  int latencySamples() const { return kFft; }

  void setAmount(float a) { amount_ = a < 0.0f ? 0.0f : (a > 1.0f ? 1.0f : a); }
  void setReductionDb(float db);  // max attenuation, default 18

  // Control thread (may allocate). Profile = mean noise power per bin (kBins values), in this class's units.
  // learnProfile() needs >= kFft samples of noise-only audio and returns false otherwise.
  bool learnProfile(const float* noise, size_t n);
  // The profile learnProfile() would set, without setting it (empty if unprepared or too short).
  std::vector<float> measureProfile(const float* noise, size_t n) const;
  bool setProfile(const std::vector<float>& binPower);
  void clearProfile() { clearRequested_.store(true, std::memory_order_release); }
  bool hasProfile() const { return hasProfile_; }

 private:
  void processFrame();
  void adoptPending();
  static constexpr int kSubWin = 6;     // minimum-statistics sub-windows
  static constexpr int kSubLen = 94;    // hops per sub-window  (6*94*128/48000 = 1.5 s)

  bool prepared_ = false;
  float amount_ = 1.0f, floorGain_ = 0.125f;
  // time-domain state
  std::vector<float> inRing_, acc_, outFifo_, win_;
  int inPos_ = 0, hopCount_ = 0, accPos_ = 0, oHead_ = 0, oTail_ = 0;
  // spectral state
  std::vector<float> re_, im_, tw_, noise_, ps_, curMin_, subMin_, aPrev2_, gPrev_, gain_, gTmp_, pending_;
  std::vector<int> bitrev_;
  int subIdx_ = 0, subCount_ = 0;
  bool first_ = true, hasProfile_ = false;
  std::atomic<bool> pendingReady_{false}, clearRequested_{false};
  std::vector<float> profile_;

  void fft(float* re, float* im, bool inverse) const;  // in place, kFft points, thread-safe (read-only tables)
};

}  // namespace hlas
