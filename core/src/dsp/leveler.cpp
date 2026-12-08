#include "hlas/dsp/leveler.h"

#include <algorithm>
#include <cmath>

namespace hlas {

void Leveler::prepare(double sampleRate) {
  sr_ = sampleRate;
  rmsCoef_ = static_cast<float>(std::exp(-1.0 / (0.2 * sr_)));  // 200 ms speech RMS
  reset();
}

void Leveler::reset() { ms_ = 0.0f; gainDb_ = 0.0f; gainLin_ = 1.0f; }

void Leveler::process(float* d, int n, float voiceProb) {
  for (int i = 0; i < n; ++i) ms_ = rmsCoef_ * ms_ + (1.0f - rmsCoef_) * d[i] * d[i];
  const float levelDb = 10.0f * std::log10(ms_ + 1e-12f);
  const bool voice = voiceProb >= 0.0f ? voiceProb > 0.6f : levelDb > -50.0f;
  if (voice && levelDb > -60.0f) {
    const float want = std::clamp(targetDb_ - levelDb, 0.0f, maxGainDb_);  // boost only: the compressor handles loud
    const float secs = static_cast<float>(n / sr_);
    const float tau = want > gainDb_ ? 1.0f : 0.3f;  // rise slowly, fall faster (no pumping)
    gainDb_ += (want - gainDb_) * (1.0f - std::exp(-secs / tau));
  }
  const float target = std::pow(10.0f, gainDb_ / 20.0f), step = (target - gainLin_) / static_cast<float>(n);
  for (int i = 0; i < n; ++i) { gainLin_ += step; d[i] *= gainLin_; }
}

}  // namespace hlas
