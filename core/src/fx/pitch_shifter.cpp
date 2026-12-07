#include "hlas/fx/pitch_shifter.h"

#include <algorithm>
#include <cmath>

#include "signalsmith-stretch/signalsmith-stretch.h"

namespace hlas {

struct PitchShifter::Impl {
  signalsmith::stretch::SignalsmithStretch<float> st{12345};  // fixed seed: deterministic output
};

PitchShifter::PitchShifter() : impl_(std::make_unique<Impl>()) {}
PitchShifter::~PitchShifter() = default;

void PitchShifter::prepare(double sampleRate, int maxBlock) {
  maxBlock_ = std::max(1, maxBlock);
  auto& st = impl_->st;
  const int block = std::max(64, static_cast<int>(0.025 * sampleRate));
  st.configure(1, block, std::max(16, block / 4));  // low-latency configuration (presets are ~140 ms)
  latency_ = st.inputLatency() + st.outputLatency();
  int sz = 1;
  while (sz < latency_ + maxBlock_ + 1) sz <<= 1;
  hist_.assign(static_cast<size_t>(sz), 0.0f);
  histMask_ = sz - 1;
  wet_.assign(static_cast<size_t>(maxBlock_), 0.0f);
  inBuf_.assign(static_cast<size_t>(maxBlock_), 0.0f);
  fadeStep_ = static_cast<float>(1.0 / (0.01 * sampleRate));
  // The library grows internal scratch buffers lazily: run it once at the largest block (and a few others)
  // so process() never allocates later.
  st.setTransposeSemitones(3.0f);
  st.setFormantSemitones(0.0f, true);
  std::vector<float> noise(static_cast<size_t>(maxBlock_)), out(static_cast<size_t>(maxBlock_));
  unsigned s = 1;
  for (auto& v : noise) { s = s * 1664525u + 1013904223u; v = static_cast<float>((s >> 8) / 8388608.0 - 1.0) * 0.1f; }
  const float* ip[1] = {noise.data()};
  float* op[1] = {out.data()};
  for (int pass = 0; pass < 3; ++pass)
    for (int len : {maxBlock_, std::max(1, maxBlock_ / 2), 1}) st.process(ip, len, op, len);
  reset();
}

void PitchShifter::reset() {
  impl_->st.reset();
  std::fill(hist_.begin(), hist_.end(), 0.0f);
  histPos_ = 0; warm_ = 0; fade_ = delayFade_ = 0.0f; running_ = false;
}

void PitchShifter::process(const float* in, float* out, int n, bool active, bool delayed) {
  while (n > 0) {
    const int c = std::min(n, maxBlock_);
    processChunk(in, out, c, active, delayed);
    in += c; out += c; n -= c;
  }
}

void PitchShifter::processChunk(const float* in, float* out, int n, bool active, bool delayed) {
  const int base = histPos_;
  for (int i = 0; i < n; ++i) hist_[static_cast<size_t>((base + i) & histMask_)] = in[i];
  histPos_ = (base + n) & histMask_;
  auto& st = impl_->st;
  if (active && !running_) { st.reset(); running_ = true; warm_ = latency_; fade_ = 0.0f; }
  if (running_) {
    st.setTransposeSemitones(semis_);
    st.setFormantSemitones(formantSemis_, preserve_);
    float* copy = inBuf_.data();  // the history ring may wrap; `in` may alias `out`
    for (int i = 0; i < n; ++i) copy[i] = hist_[static_cast<size_t>((base + i) & histMask_)];
    const float* inp[1] = {copy};
    float* outp[1] = {wet_.data()};
    st.process(inp, n, outp, n);
  }
  const float target0 = active ? 1.0f : 0.0f, delayTarget = delayed || active ? 1.0f : 0.0f;
  for (int i = 0; i < n; ++i) {
    delayFade_ = delayFade_ < delayTarget ? std::min(delayTarget, delayFade_ + fadeStep_) : std::max(delayTarget, delayFade_ - fadeStep_);
    float dry = 0.0f;
    if (!wetOnly_) {
      const float u = hist_[static_cast<size_t>((base + i) & histMask_)];
      dry = delayFade_ <= 0.0f ? u : u + delayFade_ * (hist_[static_cast<size_t>((base + i - latency_) & histMask_)] - u);
    }
    if (!running_) { out[i] = dry; continue; }
    const float target = warm_ > 0 ? 0.0f : target0;
    if (warm_ > 0) --warm_;
    fade_ = fade_ < target ? std::min(target, fade_ + fadeStep_) : std::max(target, fade_ - fadeStep_);
    out[i] = dry + fade_ * (wet_[static_cast<size_t>(i)] - dry);
  }
  if (running_ && !active && fade_ <= 0.0f) running_ = false;
}

}  // namespace hlas
