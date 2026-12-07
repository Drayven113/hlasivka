#include "hlas/dsp/saturation.h"

#include <algorithm>
#include <cmath>

#include "hlas/dsp/util.h"

namespace hlas {
namespace {
constexpr double kPi = 3.14159265358979323846;
double besselI0(double x) {
  double sum = 1.0, term = 1.0;
  for (int k = 1; k < 40; ++k) { term *= (x / (2.0 * k)) * (x / (2.0 * k)); sum += term; }
  return sum;
}
}  // namespace

void Saturation::prepare(double sampleRate, int) {
  sr_ = sampleRate;
  // Halfband low-pass (cutoff = fs_1x/2 at the 2x rate), Kaiser-windowed; unity DC gain.
  const double beta = 8.0;
  for (int i = 0; i < kTaps; ++i) {
    const int k = i - kHalf;
    const double sinc = k == 0 ? 0.5 : std::sin(kPi * k / 2.0) / (kPi * k);
    const double r = static_cast<double>(k) / kHalf;
    h_[i] = sinc * besselI0(beta * std::sqrt(std::max(0.0, 1.0 - r * r))) / besselI0(beta);
  }
  coef_ = msToCoef(10.0f, sr_);
  dry_.assign(kHalf, 0.0f);
  reset();
  drive_ = dbToGain(driveDb_);
  mixCur_ = mix_;
}

void Saturation::reset() {
  up_.init(); down_.init();
  std::fill(dry_.begin(), dry_.end(), 0.0f);
  dryPos_ = 0;
}

void Saturation::setDriveDb(float db) { driveDb_ = std::clamp(db, 0.0f, 36.0f); }
void Saturation::setMix(float mix) { mix_ = std::clamp(mix, 0.0f, 1.0f); }

void Saturation::process(float* data, int n) {
  const float driveTarget = dbToGain(driveDb_);
  for (int i = 0; i < n; ++i) {
    drive_ = driveTarget + coef_ * (drive_ - driveTarget);
    mixCur_ = mix_ + coef_ * (mixCur_ - mix_);
    const float x = data[i];
    // Level compensation: unity gain for a -12 dBFS (0.25) peak reference, whatever the drive.
    const double comp = 0.25 / std::tanh(0.25 * drive_);
    up_.push(x);
    const double y0 = 2.0 * up_.dot(h_);  // x2 restores amplitude lost to zero stuffing
    up_.push(0.0);
    const double y1 = 2.0 * up_.dot(h_);
    down_.push(std::tanh(drive_ * y0) * comp);
    const double wet = down_.dot(h_);  // sampled at the even phase: delay is exactly kHalf samples
    down_.push(std::tanh(drive_ * y1) * comp);
    const float dry = dry_[dryPos_];
    dry_[dryPos_] = x;
    if (++dryPos_ == kHalf) dryPos_ = 0;
    data[i] = dry + mixCur_ * (static_cast<float>(wet) - dry);
  }
}

}  // namespace hlas
