// McLeod Pitch Method (NSDF via FFT autocorrelation, key-maximum picking, parabolic interpolation).
// push() is real-time safe: everything is preallocated in prepare().
#pragma once
#include <cstddef>
#include <vector>

namespace hlas {

struct PitchResult {
  float hz = 0.0f, clarity = 0.0f;
  bool valid = false;
};
struct PitchFrame {
  double timeS;  // centre of the analysed frame
  float hz;      // 0 = unvoiced
  float clarity;
};
struct PitchDetectorConfig {
  int frame = 2048, hop = 256;
  float minHz = 60.0f, maxHz = 1200.0f, clarityThreshold = 0.9f;
};

class PitchDetector {
 public:
  void prepare(double sampleRate, const PitchDetectorConfig& cfg = {});
  void reset();
  void push(const float* x, int n);
  PitchResult latest() const { return last_; }

  // Offline: every hop; unvoiced frames have hz = 0. Allocates.
  static std::vector<PitchFrame> track(const float* x, size_t n, double sampleRate, const PitchDetectorConfig& cfg = {});

 private:
  void analyze();
  void fft(bool inverse);

  PitchDetectorConfig cfg_;
  double sr_ = 48000.0;
  int fftN_ = 0, minLag_ = 1, maxLag_ = 1, widx_ = 0, filled_ = 0, sinceHop_ = 0;
  std::vector<float> ring_;
  std::vector<double> re_, im_, cosT_, sinT_, nsdf_;
  std::vector<int> bitrev_, peaks_;
  PitchResult last_;
};

}  // namespace hlas
