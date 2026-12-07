// HPF (12 dB/oct) + low shelf + 6 peaking bands + high shelf.
#pragma once
#include <array>

#include "hlas/dsp/biquad.h"

namespace hlas {

struct EqBand {
  float freq = 1000.0f, gainDb = 0.0f, q = 1.0f;
  bool enabled = true;
};

class ParametricEq {
 public:
  static constexpr int kPeaks = 6;

  void prepare(double sampleRate, int maxBlock);
  void reset();
  void process(float* data, int n);

  void setHpf(float freq);  // 0 = off
  void setLowShelf(const EqBand& b);
  void setPeak(int index, const EqBand& b);  // 0..kPeaks-1
  void setHighShelf(const EqBand& b);

  double responseDb(double freq) const;

 private:
  enum { kHpf = 0, kLow = 1, kPeak0 = 2, kHigh = kPeak0 + kPeaks, kCount };
  double sr_ = 48000.0;
  float hpfFreq_ = 0.0f;
  std::array<EqBand, kCount> band_{};
  std::array<bool, kCount> active_{};
  std::array<Biquad, kCount> bq_{};
  void update(int i);
};

}  // namespace hlas
