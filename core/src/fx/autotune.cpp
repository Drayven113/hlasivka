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
  voiced_ = false; detMidi_ = 0.0f; corr_ = 0.0f; target_ = 0; hasTarget_ = false;
}

void Autotune::analyze(const float* in, int n) {
  det_.push(in, n);
  const PitchResult r = det_.latest();
  voiced_ = r.valid;
  float desired = 0.0f, coef;
  if (r.valid) {
    const double m = hzToMidi(r.hz);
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
    detMidi_ = 0.0f;
    coef = std::exp(-static_cast<float>(n / (sr_ * 0.03)));
  }
  corr_ = desired + coef * (corr_ - desired);
}

}  // namespace hlas
