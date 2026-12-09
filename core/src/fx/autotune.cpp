#include "hlas/fx/autotune.h"

#include <algorithm>
#include <cmath>

#include "hlas/analysis/music.h"

namespace hlas {

void Autotune::prepare(double sampleRate) {
  sr_ = sampleRate;
  PitchDetectorConfig c;
  c.frame = 1024; c.hop = 128;
  det_.prepare(sr_, c);
  reset();
}

void Autotune::reset() {
  det_.reset();
  voiced_ = false; detMidi_ = 0.0f; corr_ = 0.0f; target_ = 0; hasTarget_ = false; unvoicedSamples_ = 0; histN_ = 0;
}

void Autotune::analyze(const float* in, int n) {
  det_.push(in, n);
  const PitchResult r = det_.latest();
  voiced_ = r.valid;
  float desired = 0.0f, coef;
  if (r.valid) {
    unvoicedSamples_ = 0;
    if (histN_ == 5) { for (int i = 0; i < 4; ++i) hist_[i] = hist_[i + 1]; histN_ = 4; }
    hist_[histN_++] = static_cast<float>(hzToMidi(r.hz));
    float srt[5];
    std::copy(hist_, hist_ + histN_, srt);
    std::sort(srt, srt + histN_);
    const double m = srt[histN_ / 2];
    detMidi_ = static_cast<float>(m);
    const int nearest = nearestScaleNote(m, p_.key, p_.scale);
    // hysteresis: only leave the current note once the pitch has crossed the midpoint by 35 cents
    if (!hasTarget_ || !inScale(((target_ % 12) + 12) % 12, p_.key, p_.scale) ||
        (nearest != target_ && std::fabs(m - target_) - std::fabs(m - nearest) > 0.7))
      { target_ = nearest; hasTarget_ = true; }
    float err = static_cast<float>(target_ - m);
    const float dead = 0.25f * p_.humanize;  // humanize: leave small natural deviations alone
    err = std::fabs(err) <= dead ? 0.0f : err - std::copysign(dead, err);
    desired = err * p_.amount;
    coef = p_.retuneMs <= 0.0f ? 0.0f : std::exp(-static_cast<float>(n / (sr_ * 0.001 * p_.retuneMs)));
  } else {
    detMidi_ = 0.0f; histN_ = 0;
    unvoicedSamples_ = std::min(unvoicedSamples_ + n, 1 << 30);
    if (unvoicedSamples_ > static_cast<int>(0.1 * sr_)) hasTarget_ = false;  // new phrase: snap to the nearest note
    coef = std::exp(-static_cast<float>(n / (sr_ * 0.03)));
  }
  corr_ = desired + coef * (corr_ - desired);
}

}  // namespace hlas
