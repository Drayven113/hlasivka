// tanh saturation with 2x oversampling (linear-phase halfband FIR). Latency is constant and reported;
// the dry path of the mix is delayed by the same amount.
#pragma once
#include <vector>

namespace hlas {

class Saturation {
 public:
  void prepare(double sampleRate, int maxBlock);
  void reset();
  void process(float* data, int n);
  int latencySamples() const { return kHalf; }

  void setDriveDb(float db);
  void setMix(float mix);  // 0..1

 private:
  static constexpr int kHalf = 15;            // taps = 2*kHalf+1 at the 2x rate; kHalf must be odd
  static constexpr int kTaps = 2 * kHalf + 1;
  struct Hist {
    std::vector<double> buf;  // doubled ring so the newest kTaps samples are contiguous
    int pos = 0;
    void init() { buf.assign(2 * kTaps, 0.0); pos = 0; }
    void push(double v) { buf[pos] = buf[pos + kTaps] = v; if (++pos == kTaps) pos = 0; }
    double dot(const double* h) const {
      double s = 0.0;
      const double* p = &buf[pos];  // oldest first
      for (int k = 0; k < kTaps; ++k) s += p[k] * h[kTaps - 1 - k];
      return s;
    }
  };
  double h_[kTaps] = {};
  Hist up_, down_;
  std::vector<float> dry_;  // ring of kHalf samples
  int dryPos_ = 0;
  float driveDb_ = 0.0f, mix_ = 1.0f;
  float drive_ = 1.0f, mixCur_ = 1.0f, coef_ = 0.0f;
  double sr_ = 48000.0;
};

}  // namespace hlas
