#include "hlas/dsp/spectral_noise_reducer.h"

#include <algorithm>
#include <cmath>

#include "hlas/dsp/util.h"

namespace hlas {
namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr float kBias = 2.0f;      // min-statistics under-estimates the mean power of smoothed noise
constexpr float kSmoothPs = 0.85f; // periodogram smoothing for the tracker
constexpr float kAlphaDd = 0.98f;  // decision-directed memory
constexpr float kTempHold = 0.85f; // gains may fall by at most 15 % per hop (no flutter / "musical noise")
constexpr float kNoiseFloor = 1e-12f;
constexpr int kOutSize = 1024;     // output FIFO (power of two)
}  // namespace

void SpectralNoiseReducer::prepare(double, int) {
  win_.resize(kFft); tw_.resize(kFft); bitrev_.resize(kFft);
  for (int i = 0; i < kFft; ++i) win_[i] = static_cast<float>(std::sin(kPi * i / kFft));  // sqrt of periodic Hann
  for (int k = 0; k < kFft / 2; ++k) {
    tw_[2 * k] = static_cast<float>(std::cos(2.0 * kPi * k / kFft));
    tw_[2 * k + 1] = static_cast<float>(std::sin(2.0 * kPi * k / kFft));
  }
  for (int i = 0, bits = 9; i < kFft; ++i) {
    int r = 0; for (int b = 0; b < bits; ++b) r |= ((i >> b) & 1) << (bits - 1 - b);
    bitrev_[i] = r;
  }
  inRing_.assign(kFft, 0.0f); acc_.assign(kFft, 0.0f); outFifo_.assign(kOutSize, 0.0f);
  re_.assign(kFft, 0.0f); im_.assign(kFft, 0.0f);
  for (auto* v : {&noise_, &ps_, &curMin_, &aPrev2_, &gPrev_, &gain_, &gTmp_, &pending_, &profile_})
    v->assign(kBins, 0.0f);
  subMin_.assign(static_cast<size_t>(kSubWin) * kBins, 1e30f);
  prepared_ = true;
  reset();
}

void SpectralNoiseReducer::reset() {
  if (!prepared_) return;
  std::fill(inRing_.begin(), inRing_.end(), 0.0f);
  std::fill(acc_.begin(), acc_.end(), 0.0f);
  std::fill(outFifo_.begin(), outFifo_.end(), 0.0f);
  std::fill(aPrev2_.begin(), aPrev2_.end(), 0.0f);
  std::fill(gPrev_.begin(), gPrev_.end(), 1.0f);
  inPos_ = hopCount_ = accPos_ = 0;
  oHead_ = 0; oTail_ = kHop;  // prefill kHop zeros: total latency = kFft
  subIdx_ = subCount_ = 0;
  first_ = true;
}

void SpectralNoiseReducer::setReductionDb(float db) { floorGain_ = dbToGain(-(db < 0.0f ? -db : db)); }

void SpectralNoiseReducer::fft(float* re, float* im, bool inverse) const {
  for (int i = 0; i < kFft; ++i) {
    const int j = bitrev_[i];
    if (j > i) { std::swap(re[i], re[j]); std::swap(im[i], im[j]); }
  }
  for (int len = 2; len <= kFft; len <<= 1) {
    const int half = len >> 1, step = kFft / len;
    for (int i = 0; i < kFft; i += len)
      for (int j = 0; j < half; ++j) {
        const float wr = tw_[2 * j * step], wi = inverse ? tw_[2 * j * step + 1] : -tw_[2 * j * step + 1];
        const int a = i + j, b = a + half;
        const float tr = re[b] * wr - im[b] * wi, ti = re[b] * wi + im[b] * wr;
        re[b] = re[a] - tr; im[b] = im[a] - ti;
        re[a] += tr; im[a] += ti;
      }
  }
}

std::vector<float> SpectralNoiseReducer::measureProfile(const float* noise, size_t n) const {
  if (!prepared_ || n < static_cast<size_t>(kFft)) return {};
  std::vector<float> re(kFft), im(kFft), mean(kBins, 0.0f);
  int frames = 0;
  for (size_t s = 0; s + kFft <= n; s += kHop, ++frames) {
    for (int i = 0; i < kFft; ++i) { re[i] = noise[s + i] * win_[i]; im[i] = 0.0f; }
    fft(re.data(), im.data(), false);
    for (int k = 0; k < kBins; ++k) mean[k] += re[k] * re[k] + im[k] * im[k];
  }
  for (auto& m : mean) m /= static_cast<float>(frames);
  return mean;
}

bool SpectralNoiseReducer::learnProfile(const float* noise, size_t n) { return setProfile(measureProfile(noise, n)); }

bool SpectralNoiseReducer::setProfile(const std::vector<float>& binPower) {
  if (!prepared_ || binPower.size() != static_cast<size_t>(kBins)) return false;
  std::copy(binPower.begin(), binPower.end(), pending_.begin());  // do not call concurrently with itself
  pendingReady_.store(true, std::memory_order_release);
  return true;
}

void SpectralNoiseReducer::adoptPending() {
  if (clearRequested_.exchange(false, std::memory_order_acq_rel)) hasProfile_ = false;
  if (pendingReady_.exchange(false, std::memory_order_acq_rel)) {
    profile_ = pending_;  // same size: copy assignment reuses storage, no allocation
    hasProfile_ = true;
  }
}

void SpectralNoiseReducer::processFrame() {
  adoptPending();
  for (int i = 0; i < kFft; ++i) { re_[i] = inRing_[(inPos_ + i) & (kFft - 1)] * win_[i]; im_[i] = 0.0f; }
  fft(re_.data(), im_.data(), false);

  float* ps = ps_.data();
  for (int k = 0; k < kBins; ++k) {
    const float p = re_[k] * re_[k] + im_[k] * im_[k];
    gTmp_[k] = p;  // keep the periodogram for this frame
  }
  // Minimum-statistics tracker (always runs so removing a profile falls back seamlessly).
  if (first_) {
    for (int k = 0; k < kBins; ++k) { ps[k] = gTmp_[k]; curMin_[k] = ps[k]; }
    std::fill(subMin_.begin(), subMin_.end(), 1e30f);
    first_ = false;
  } else {
    for (int k = 0; k < kBins; ++k) {
      ps[k] = kSmoothPs * ps[k] + (1.0f - kSmoothPs) * gTmp_[k];
      curMin_[k] = std::min(curMin_[k], ps[k]);
    }
  }
  if (++subCount_ >= kSubLen) {
    std::copy(curMin_.begin(), curMin_.end(), subMin_.begin() + static_cast<size_t>(subIdx_) * kBins);
    subIdx_ = (subIdx_ + 1) % kSubWin;
    subCount_ = 0;
    for (int k = 0; k < kBins; ++k) curMin_[k] = ps[k];
  }
  for (int k = 0; k < kBins; ++k) {
    float m = curMin_[k];
    for (int u = 0; u < kSubWin; ++u) m = std::min(m, subMin_[static_cast<size_t>(u) * kBins + k]);
    noise_[k] = m * kBias;
  }

  // Decision-directed Wiener gain.
  for (int k = 0; k < kBins; ++k) {
    const float nz = std::max(hasProfile_ ? profile_[k] : noise_[k], kNoiseFloor);
    const float gamma = gTmp_[k] / nz;
    const float xi = kAlphaDd * aPrev2_[k] / nz + (1.0f - kAlphaDd) * std::max(gamma - 1.0f, 0.0f);
    gain_[k] = xi / (1.0f + xi);
  }
  // Frequency smoothing, then temporal hold and floor.
  for (int k = 0; k < kBins; ++k) {
    const float l = gain_[k > 0 ? k - 1 : 0], r = gain_[k < kBins - 1 ? k + 1 : kBins - 1];
    float g = 0.25f * l + 0.5f * gain_[k] + 0.25f * r;
    g = std::max({g, kTempHold * gPrev_[k], floorGain_});
    gPrev_[k] = g;
    gTmp_[k] = g;
  }
  for (int k = 0; k < kBins; ++k) {
    const float p = re_[k] * re_[k] + im_[k] * im_[k];  // before applying the gain
    aPrev2_[k] = gTmp_[k] * gTmp_[k] * p;
    const float ge = 1.0f + amount_ * (gTmp_[k] - 1.0f);
    re_[k] *= ge; im_[k] *= ge;
    if (k > 0 && k < kFft / 2) { re_[kFft - k] *= ge; im_[kFft - k] *= ge; }
  }
  fft(re_.data(), im_.data(), true);

  const float scale = 0.5f / kFft;  // IFFT 1/N and sqrt-Hann^2 overlap sum of 2 at hop N/4
  for (int i = 0; i < kFft; ++i) acc_[(accPos_ + i) & (kFft - 1)] += re_[i] * win_[i] * scale;
  for (int j = 0; j < kHop; ++j) {
    const int idx = (accPos_ + j) & (kFft - 1);
    outFifo_[oTail_] = acc_[idx];
    oTail_ = (oTail_ + 1) & (kOutSize - 1);
    acc_[idx] = 0.0f;
  }
  accPos_ = (accPos_ + kHop) & (kFft - 1);
}

void SpectralNoiseReducer::process(float* data, int n) {
  for (int i = 0; i < n; ++i) {
    inRing_[inPos_] = data[i];
    inPos_ = (inPos_ + 1) & (kFft - 1);
    if (++hopCount_ == kHop) { hopCount_ = 0; processFrame(); }
    data[i] = outFifo_[oHead_];
    oHead_ = (oHead_ + 1) & (kOutSize - 1);
  }
}

}  // namespace hlas
