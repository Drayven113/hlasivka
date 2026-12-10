#include "hlas/fx/reverb.h"

#include <algorithm>
#include <cmath>

namespace hlas {
namespace {
constexpr int kBase48[8] = {1087, 1283, 1427, 1597, 1759, 1933, 2083, 2269};  // ~22..47 ms at 48 kHz, mutually near-coprime
constexpr float kTap[8] = {1, -1, 1, 1, -1, 1, -1, -1};  // one signed tap over ALL lines (no cancellation)
float typeScale(ReverbType t) { return t == ReverbType::Hall ? 1.6f : t == ReverbType::Plate ? 0.6f : 0.9f; }
// Beyond the delay-line lengths the types differ in decay and colour: plate = short and bright, room = short and
// warm, hall = long and dark with a little extra pre-delay.
float typeDecay(ReverbType t) { return t == ReverbType::Hall ? 1.5f : t == ReverbType::Plate ? 0.8f : 0.55f; }
float typeDamp(ReverbType t) { return t == ReverbType::Hall ? 1.5f : t == ReverbType::Plate ? 0.25f : 1.0f; }
float typePre(ReverbType t) { return t == ReverbType::Hall ? 18.0f : 0.0f; }
constexpr float kMaxScale = 1.6f;
constexpr int kApBase48[4] = {142, 107, 379, 277};
constexpr float kApGain = 0.55f;
constexpr double kErMs[5] = {9.0, 17.0, 26.0, 38.0, 52.0};
constexpr float kErGain[5] = {0.6f, -0.5f, 0.4f, -0.33f, 0.25f};
float typeEr(ReverbType t) { return t == ReverbType::Hall ? 0.35f : t == ReverbType::Plate ? 0.25f : 0.55f; }
}  // namespace

void Reverb::prepare(double sampleRate, int /*maxBlock*/) {
  sr_ = sampleRate;
  for (int i = 0; i < kLines; ++i)
    line_[i].assign(static_cast<size_t>(std::ceil(kBase48[i] * kMaxScale * sr_ / 48000.0)) + 8, 0.0f);
  pre_.assign(static_cast<size_t>(sr_ * 0.3) + 8, 0.0f);
  for (int i = 0; i < kAp; ++i) {
    apLen_[i] = std::max(8, static_cast<int>(std::lround(kApBase48[i] * sr_ / 48000.0)));
    ap_[i].assign(static_cast<size_t>(apLen_[i]), 0.0f);
  }
  for (int i = 0; i < kLines; ++i) lfo_[i] = 6.2831853 * i / kLines;
  hp_.prepare(sr_, 0); hp_.setHighpass(200.0, 0.707);
  lp8_.prepare(sr_, 0); lp8_.setLowpass(std::min(8000.0, 0.45 * sr_), 0.707);
  mixStep_ = static_cast<float>(1.0 / (0.05 * sr_));
  laidOut_ = false;
  layout();
  reset();
}

void Reverb::reset() {
  for (auto& l : line_) std::fill(l.begin(), l.end(), 0.0f);
  std::fill(pre_.begin(), pre_.end(), 0.0f);
  for (auto& a : ap_) std::fill(a.begin(), a.end(), 0.0f);
  std::fill(apPos_, apPos_ + kAp, 0);
  std::fill(lp_, lp_ + kLines, 0.0f);
  std::fill(pos_, pos_ + kLines, 0);
  prePos_ = 0;
  mixCur_ = 0.0f;
  hp_.reset(); lp8_.reset();
}

void Reverb::layout() {
  for (int i = 0; i < kLines; ++i) {
    int l = static_cast<int>(std::lround(kBase48[i] * typeScale(p_.type) * sr_ / 48000.0)) | 1;
    len_[i] = std::clamp(l, 8, static_cast<int>(line_[i].size()) - 1);
  }
  layoutType_ = p_.type;
  laidOut_ = true;
}

void Reverb::setParams(const EffectsParams::Reverb& p) {
  const bool typeChanged = !laidOut_ || p.type != layoutType_;
  p_ = p;
  if (typeChanged) { layout(); for (auto& l : line_) std::fill(l.begin(), l.end(), 0.0f); std::fill(pos_, pos_ + kLines, 0); }
  // RT60 = sizeS: a line of d samples loses 60 dB over sizeS seconds -> gain 10^(-3 d / (sr * RT60))
  for (int i = 0; i < kLines; ++i) g_[i] = std::pow(10.0f, static_cast<float>(-3.0 * len_[i] / (sr_ * std::max(0.05f, p_.sizeS * typeDecay(p_.type)))));
  damp_ = std::min(0.92f, (0.05f + 0.6f * p_.damping) * typeDamp(p_.type));
  preLen_ = std::clamp(static_cast<int>((p_.preDelayMs + typePre(p_.type)) * 0.001 * sr_), 0, static_cast<int>(pre_.size()) - 1 - static_cast<int>(0.06 * sr_));
  erGain_ = typeEr(p_.type);
}

void Reverb::process(float* d, int n) {
  const float target = p_.on ? p_.mix : 0.0f;
  if (mixCur_ <= 0.0f && target <= 0.0f) {
    if (dirty_) { reset(); dirty_ = false; }  // tail finished: clear so the next activation starts clean
    return;
  }
  dirty_ = true;
  for (int s = 0; s < n; ++s) {
    mixCur_ = mixCur_ < target ? std::min(target, mixCur_ + mixStep_) : std::max(target, mixCur_ - mixStep_);
    const float dry = d[s];
    // pre-delay
    pre_[static_cast<size_t>(prePos_)] = hp_.processSample(dry);
    const int psz = static_cast<int>(pre_.size());
    auto preAt = [&](int delay) { int r = prePos_ - delay; if (r < 0) r += psz; return pre_[static_cast<size_t>(r)]; };
    float in = preAt(preLen_) * 0.5f;
    for (int a = 0; a < kAp; ++a) {  // Schroeder allpass: smears the input into a dense burst
      float& st = ap_[a][static_cast<size_t>(apPos_[a])];
      const float v = in - kApGain * st;
      in = st + kApGain * v;
      st = v;
      if (++apPos_[a] == apLen_[a]) apPos_[a] = 0;
    }
    const float x = in;
    float er = 0.0f;
    for (int e = 0; e < 5; ++e) er += kErGain[e] * preAt(preLen_ + static_cast<int>(kErMs[e] * 0.001 * sr_));
    if (++prePos_ == psz) prePos_ = 0;

    float y[kLines], f[kLines], sum = 0.0f, oa = 0.0f;
    const float depth = static_cast<float>(3.0 * sr_ / 48000.0);
    for (int i = 0; i < kLines; ++i) {
      lfo_[i] += 6.2831853 * (0.27 + 0.083 * i) / sr_;
      if (lfo_[i] > 6.2831853) lfo_[i] -= 6.2831853;
      const float k = depth * (0.5f + 0.5f * static_cast<float>(std::sin(lfo_[i])));
      const int ik = static_cast<int>(k);
      const float fr = k - static_cast<float>(ik);
      int ia = pos_[i] + ik, ib = ia + 1;
      if (ia >= len_[i]) ia -= len_[i];
      if (ib >= len_[i]) ib -= len_[i];
      y[i] = line_[i][static_cast<size_t>(ia)] * (1.0f - fr) + line_[i][static_cast<size_t>(ib)] * fr;
      lp_[i] = (1.0f - damp_) * y[i] + damp_ * lp_[i];
      f[i] = g_[i] * lp_[i];
      sum += f[i];
      oa += kTap[i] * y[i];
    }
    const float h = sum * 0.25f;  // Householder: I - (2/N) 1 1^T
    for (int i = 0; i < kLines; ++i) {
      line_[i][static_cast<size_t>(pos_[i])] = f[i] - h + x * (i & 1 ? -1.0f : 1.0f);
      if (++pos_[i] >= len_[i]) pos_[i] = 0;
    }
    const float wet = lp8_.processSample(oa * 0.35f + erGain_ * er * 0.5f);
    d[s] = dry + mixCur_ * (wet - dry);
  }
  if (!std::isfinite(lp_[0])) reset();  // belt and braces
}

}  // namespace hlas
