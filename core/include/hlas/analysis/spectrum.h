// Offline spectrum analysis for calibration: STFT power frames and a long-term average spectrum (LTAS) in
// third-octave bands 50 Hz - 16 kHz. Not real-time (allocates).
#pragma once
#include <array>
#include <cstddef>
#include <functional>
#include <vector>

namespace hlas {

constexpr int kThirdOctaves = 26;
// Nominal IEC centres 50, 63, 80, ... 12500, 16000 Hz.
const std::array<float, kThirdOctaves>& thirdOctaveCenters();

// STFT, FFT 4096, Hann, hop 1024. Calls fn(power, frameStart, frameRmsDb) per full frame. power has kFft/2+1
// one-sided bins scaled (Parseval) so that their sum equals the Hann-weighted mean square of the frame: a band
// sum in dB is that band's level in dBFS-RMS. frameRmsDb is the plain (unwindowed) RMS of the frame.
struct Stft {
  static constexpr int kFft = 4096, kHop = 1024, kBins = kFft / 2 + 1;
  static void forEach(const float* x, size_t n, const std::function<void(const float* power, size_t start, float rmsDb)>& fn);
};

class ThirdOctaveAnalyzer {
 public:
  explicit ThirdOctaveAnalyzer(double sampleRate) : sr_(sampleRate) {}
  // Accumulates frames; `keep(frameRmsDb)` gates frames (e.g. active speech only). Empty = all frames.
  void add(const float* x, size_t n, const std::function<bool(float frameRmsDb)>& keep = {});
  int frames() const { return frames_; }
  // Mean band power in dBFS per third-octave band (-200 for bands with no data / no frames).
  std::array<float, kThirdOctaves> bandsDb() const;

 private:
  double sr_;
  std::array<double, kThirdOctaves> sum_{};
  int frames_ = 0;
};

}  // namespace hlas
