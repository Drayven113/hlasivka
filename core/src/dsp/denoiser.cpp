#include "hlas/dsp/denoiser.h"

#include <algorithm>

#include <rnnoise.h>

namespace hlas {

Denoiser::~Denoiser() { if (st_) rnnoise_destroy(st_); }

void Denoiser::prepare(double sampleRate, int maxBlock) {
  active_ = sampleRate > 47999.0 && sampleRate < 48001.0;
  if (!active_ && st_) { rnnoise_destroy(st_); st_ = nullptr; }
  spectral_.prepare(sampleRate, maxBlock);
  in_.assign(kFrame, 0.0f);
  wet_.assign(kFrame, 0.0f);
  dryPrev_.assign(kFrame, 0.0f);
  int cap = 1;
  while (cap < 2 * kFrame + maxBlock + 1) cap <<= 1;  // FIFO never holds more than latency + block + frame
  ring_.assign(static_cast<size_t>(cap), 0.0f);
  rMask_ = cap - 1;
  reset();
}

void Denoiser::reset() {
  if (!active_) return;
  // rnnoise_init() on a live state leaks its internal allocations, so recreate (control thread only).
  if (st_) rnnoise_destroy(st_);
  st_ = rnnoise_create(nullptr);
  if (!st_) { active_ = false; return; }  // out of memory: behave as bypass
  spectral_.reset();
  amountCur_ = amount_;
  std::fill(in_.begin(), in_.end(), 0.0f);
  std::fill(dryPrev_.begin(), dryPrev_.end(), 0.0f);
  inCount_ = 0;
  rHead_ = rTail_ = 0;
  for (int i = 0; i < kFrame; ++i) ring_[rTail_++ & rMask_] = 0.0f;  // latency prefill
  rTail_ &= rMask_;
  vad_.store(0.0f, std::memory_order_relaxed);
}

void Denoiser::setAmount(float a) {
  amount_ = a < 0.0f ? 0.0f : (a > 1.0f ? 1.0f : a);
  spectral_.setAmount(amount_);
}

void Denoiser::processFrame() {
  const float vad = rnnoise_process_frame(st_, wet_.data(), in_.data());
  vad_.store(vad, std::memory_order_relaxed);
  const float s = 1.0f / 32768.0f, a0 = amountCur_, da = (amount_ - a0) / kFrame;  // ramp: no zipper noise
  amountCur_ = amount_;
  for (int i = 0; i < kFrame; ++i) {
    const float a = a0 + da * (i + 1);
    ring_[rTail_] = (a * wet_[i] + (1.0f - a) * dryPrev_[i]) * s;  // mixing the same frame would comb-filter (robotic)
    rTail_ = (rTail_ + 1) & rMask_;
  }
  std::copy(in_.begin(), in_.end(), dryPrev_.begin());
}

void Denoiser::process(float* data, int n) {
  if (!active_) return;
  spectral_.process(data, n);
  for (int i = 0; i < n; ++i) {
    in_[inCount_++] = data[i] * 32768.0f;
    if (inCount_ == kFrame) { processFrame(); inCount_ = 0; }
    data[i] = ring_[rHead_];
    rHead_ = (rHead_ + 1) & rMask_;
  }
}

}  // namespace hlas
