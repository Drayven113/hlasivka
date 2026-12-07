#include "hlas/dsp/limiter.h"

#include <algorithm>
#include <cmath>

#include "hlas/dsp/util.h"

namespace hlas {

void Limiter::setCeilingDb(float db) { ceiling_ = dbToGain(db); }
void Limiter::setReleaseMs(float ms) { releaseMs_ = ms; relCoef_ = msToCoef(ms, sr_); }

void Limiter::prepare(double sampleRate, int) {
  sr_ = sampleRate;
  look_ = std::max(1, static_cast<int>(std::lround(lookaheadMs_ * 0.001 * sr_)));
  const size_t len = static_cast<size_t>(look_) + 1;
  delay_.assign(len, 0.0f);
  req_.assign(len, 1.0f);
  avgBuf_.assign(len, 1.0f);
  setReleaseMs(releaseMs_);
  reset();
}

void Limiter::reset() {
  std::fill(delay_.begin(), delay_.end(), 0.0f);
  std::fill(req_.begin(), req_.end(), 1.0f);
  std::fill(avgBuf_.begin(), avgBuf_.end(), 1.0f);
  pos_ = 0; env_ = 1.0f; curGain_ = 1.0f;
  sum_ = static_cast<double>(look_ + 1);
}

float Limiter::gainReductionDb() const { return -gainToDb(curGain_); }

// Gain = moving average (over look_+1 samples) of a release-shaped envelope that is never above the
// sliding minimum of the required gain over the same window; that bounds the delayed sample's gain by
// its own required gain, so the output cannot exceed the ceiling.
void Limiter::process(float* data, int n) {
  const int len = look_ + 1;
  for (int i = 0; i < n; ++i) {
    const float x = data[i];
    const float a = std::fabs(x);
    req_[pos_] = a > ceiling_ ? ceiling_ / a : 1.0f;
    float m = 1.0f;  // shortcut: O(look) sliding min, fine at 2 ms; use a deque if look grows
    for (int k = 0; k < len; ++k) m = std::min(m, req_[k]);
    env_ = m < env_ ? m : m + relCoef_ * (env_ - m);  // stays <= m
    sum_ += static_cast<double>(env_) - static_cast<double>(avgBuf_[pos_]);
    avgBuf_[pos_] = env_;
    curGain_ = static_cast<float>(sum_ / len);
    delay_[pos_] = x;
    const float delayed = delay_[pos_ + 1 == len ? 0 : pos_ + 1];  // exactly look_ samples old
    data[i] = delayed * curGain_;
    if (++pos_ == len) pos_ = 0;
  }
}

}  // namespace hlas
