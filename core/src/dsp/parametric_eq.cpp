#include "hlas/dsp/parametric_eq.h"

namespace hlas {

void ParametricEq::prepare(double sampleRate, int maxBlock) {
  sr_ = sampleRate;
  for (auto& b : bq_) b.prepare(sampleRate, maxBlock);
  for (int i = 0; i < kCount; ++i) update(i);
}
void ParametricEq::reset() { for (auto& b : bq_) b.reset(); }

void ParametricEq::process(float* data, int n) {
  for (int i = 0; i < kCount; ++i)
    if (active_[i]) bq_[i].process(data, n);
}

void ParametricEq::update(int i) {
  const EqBand& b = band_[i];
  if (i == kHpf) {
    active_[i] = hpfFreq_ > 0.0f;
    if (active_[i]) bq_[i].setHighpass(hpfFreq_, 0.7071);
    return;
  }
  active_[i] = b.enabled && b.gainDb != 0.0f;
  if (!active_[i]) return;
  if (i == kLow) bq_[i].setLowShelf(b.freq, b.gainDb, b.q);
  else if (i == kHigh) bq_[i].setHighShelf(b.freq, b.gainDb, b.q);
  else bq_[i].setPeaking(b.freq, b.gainDb, b.q);
}

void ParametricEq::setHpf(float freq) { hpfFreq_ = freq; update(kHpf); }
void ParametricEq::setLowShelf(const EqBand& b) { band_[kLow] = b; update(kLow); }
void ParametricEq::setHighShelf(const EqBand& b) { band_[kHigh] = b; update(kHigh); }
void ParametricEq::setPeak(int index, const EqBand& b) {
  if (index < 0 || index >= kPeaks) return;
  band_[kPeak0 + index] = b; update(kPeak0 + index);
}

double ParametricEq::responseDb(double freq) const {
  double db = 0.0;
  for (int i = 0; i < kCount; ++i)
    if (active_[i]) db += bq_[i].magnitudeDb(freq);
  return db;
}

}  // namespace hlas
