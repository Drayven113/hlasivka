#include "hlas/fx/voice_fx.h"

#include <algorithm>
#include <cmath>

namespace hlas {
namespace {
constexpr double kTwoPi = 6.28318530717958647692;
}

void VoiceFx::prepare(double sampleRate, int maxBlock) {
  sr_ = sampleRate;
  for (auto& b : a_) b.prepare(sr_, maxBlock);
  peak_.prepare(sr_, maxBlock); shelf_.prepare(sr_, maxBlock);
  combLen_ = std::max(1, static_cast<int>(0.003 * sr_));
  comb_.assign(static_cast<size_t>(combLen_) + 1, 0.0f);
  configure();
  reset();
}

void VoiceFx::reset() {
  for (auto& b : a_) b.reset();
  peak_.reset(); shelf_.reset();
  std::fill(comb_.begin(), comb_.end(), 0.0f);
  combPos_ = holdCount_ = 0; phase_ = 0.0; held_ = 0.0f;
}

void VoiceFx::setParams(const EffectsParams::VoiceFx& p) {
  const bool typeChanged = p.type != p_.type;
  p_ = p;
  if (typeChanged) { configure(); reset(); }
}

void VoiceFx::configure() {
  const double hi = 0.45 * sr_;
  auto band = [&](double lo, double up) {
    a_[0].setHighpass(lo, 0.707); a_[1].setHighpass(lo, 0.707);
    a_[2].setLowpass(std::min(up, hi), 0.707); a_[3].setLowpass(std::min(up, hi), 0.707);
  };
  switch (p_.type) {
    case VoiceFxType::Radio: band(400, 3500); break;
    case VoiceFxType::Telephone: band(300, 3400); break;
    case VoiceFxType::Megaphone: band(600, 4000); peak_.setPeaking(std::min(1500.0, hi), 6.0, 2.0); break;
    case VoiceFxType::Demon: shelf_.setLowShelf(200.0, 6.0, 0.707); break;
    default: break;
  }
}

void VoiceFx::process(float* d, int n, const float* demonShifted) {
  const float amt = std::clamp(p_.amount, 0.0f, 1.0f);
  switch (p_.type) {
    case VoiceFxType::None: return;
    case VoiceFxType::Robot: {
      const double inc = kTwoPi * 100.0 / sr_;
      for (int i = 0; i < n; ++i) {
        const float r = d[i] * static_cast<float>(std::sin(phase_));
        phase_ += inc; if (phase_ > kTwoPi) phase_ -= kTwoPi;
        comb_[static_cast<size_t>(combPos_)] = r;
        int rp = combPos_ - combLen_; if (rp < 0) rp += static_cast<int>(comb_.size());
        if (++combPos_ == static_cast<int>(comb_.size())) combPos_ = 0;
        const float wet = (r + 0.5f * comb_[static_cast<size_t>(rp)]) * 1.3f;
        d[i] += amt * (wet - d[i]);
      }
      return;
    }
    case VoiceFxType::Radio:
    case VoiceFxType::Telephone:
    case VoiceFxType::Megaphone: {
      const bool radio = p_.type == VoiceFxType::Radio, tel = p_.type == VoiceFxType::Telephone;
      const float drive = radio ? 1.5f : tel ? 3.0f : 6.0f, makeup = radio ? 1.0f : tel ? 0.8f : 0.6f;
      for (int i = 0; i < n; ++i) {
        float w = a_[3].processSample(a_[2].processSample(a_[1].processSample(a_[0].processSample(d[i]))));
        if (p_.type == VoiceFxType::Megaphone) w = peak_.processSample(w);
        w = std::tanh(w * drive) * makeup / std::sqrt(drive);
        if (radio) { noise_ = noise_ * 1664525u + 1013904223u; w += 0.004f * static_cast<float>((noise_ >> 8) / 8388608.0 - 1.0); }
        d[i] += amt * (w - d[i]);
      }
      return;
    }
    case VoiceFxType::Bitcrush: {
      const float bits = 12.0f - 8.0f * amt;
      const float q = std::exp2(bits - 1.0f);
      const int hold = 1 + static_cast<int>(amt * 15.0f);
      for (int i = 0; i < n; ++i) {
        if (holdCount_ <= 0) { held_ = std::round(std::clamp(d[i], -1.0f, 1.0f) * q) / q; holdCount_ = hold; }
        --holdCount_;
        d[i] = held_;
      }
      return;
    }
    case VoiceFxType::Demon: {
      if (!demonShifted) return;
      for (int i = 0; i < n; ++i) {
        float w = shelf_.processSample(demonShifted[i]);
        w = std::tanh(w * 2.0f) * 0.7f;
        d[i] += amt * (w - d[i]);
      }
      return;
    }
  }
}

}  // namespace hlas
