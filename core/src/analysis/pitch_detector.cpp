#include "hlas/analysis/pitch_detector.h"

#include <algorithm>
#include <cmath>

namespace hlas {
namespace { constexpr double kPi = 3.14159265358979323846; }

void PitchDetector::prepare(double sampleRate, const PitchDetectorConfig& cfg) {
  sr_ = sampleRate;
  cfg_ = cfg;
  cfg_.frame = std::max(64, cfg_.frame);
  cfg_.hop = std::clamp(cfg_.hop, 1, cfg_.frame);
  fftN_ = 1;
  while (fftN_ < 2 * cfg_.frame) fftN_ <<= 1;
  minLag_ = std::max(2, static_cast<int>(std::floor(sr_ / cfg_.maxHz)));
  maxLag_ = std::min(cfg_.frame - 2, static_cast<int>(std::ceil(sr_ / cfg_.minHz)) + 1);
  ring_.assign(static_cast<size_t>(cfg_.frame), 0.0f);
  re_.assign(static_cast<size_t>(fftN_), 0.0);
  im_.assign(static_cast<size_t>(fftN_), 0.0);
  nsdf_.assign(static_cast<size_t>(cfg_.frame), 0.0);
  peaks_.assign(256, 0);
  cosT_.resize(static_cast<size_t>(fftN_ / 2));
  sinT_.resize(static_cast<size_t>(fftN_ / 2));
  for (int i = 0; i < fftN_ / 2; ++i) {
    cosT_[static_cast<size_t>(i)] = std::cos(2.0 * kPi * i / fftN_);
    sinT_[static_cast<size_t>(i)] = std::sin(2.0 * kPi * i / fftN_);
  }
  bitrev_.assign(static_cast<size_t>(fftN_), 0);
  int bits = 0;
  while ((1 << bits) < fftN_) ++bits;
  for (int i = 0; i < fftN_; ++i) {
    int r = 0;
    for (int b = 0; b < bits; ++b) if (i & (1 << b)) r |= 1 << (bits - 1 - b);
    bitrev_[static_cast<size_t>(i)] = r;
  }
  reset();
}

void PitchDetector::reset() {
  std::fill(ring_.begin(), ring_.end(), 0.0f);
  widx_ = filled_ = sinceHop_ = 0;
  last_ = {};
}

void PitchDetector::push(const float* x, int n) {
  for (int i = 0; i < n; ++i) {
    ring_[static_cast<size_t>(widx_)] = x[i];
    if (++widx_ == cfg_.frame) widx_ = 0;
    if (filled_ < cfg_.frame) ++filled_;
    if (++sinceHop_ >= cfg_.hop) {
      sinceHop_ = 0;
      if (filled_ >= cfg_.frame) analyze();
    }
  }
}

void PitchDetector::fft(bool inverse) {
  const int n = fftN_;
  for (int i = 0; i < n; ++i) {
    const int j = bitrev_[static_cast<size_t>(i)];
    if (j > i) { std::swap(re_[static_cast<size_t>(i)], re_[static_cast<size_t>(j)]); std::swap(im_[static_cast<size_t>(i)], im_[static_cast<size_t>(j)]); }
  }
  for (int len = 2; len <= n; len <<= 1) {
    const int half = len / 2, step = n / len;
    for (int i = 0; i < n; i += len) {
      for (int k = 0; k < half; ++k) {
        const double wr = cosT_[static_cast<size_t>(k * step)], wi = (inverse ? 1.0 : -1.0) * sinT_[static_cast<size_t>(k * step)];
        const size_t a = static_cast<size_t>(i + k), b = a + static_cast<size_t>(half);
        const double tr = re_[b] * wr - im_[b] * wi, ti = re_[b] * wi + im_[b] * wr;
        re_[b] = re_[a] - tr; im_[b] = im_[a] - ti;
        re_[a] += tr; im_[a] += ti;
      }
    }
  }
}

void PitchDetector::analyze() {
  const int W = cfg_.frame;
  for (int i = 0; i < W; ++i) re_[static_cast<size_t>(i)] = ring_[static_cast<size_t>((widx_ + i) % W)];
  std::fill(re_.begin() + W, re_.end(), 0.0);
  std::fill(im_.begin(), im_.end(), 0.0);
  double m = 0.0;
  for (int i = 0; i < W; ++i) m += re_[static_cast<size_t>(i)] * re_[static_cast<size_t>(i)];
  if (m < 1e-9 * W) { last_ = {}; return; }  // silence
  fft(false);
  for (int i = 0; i < fftN_; ++i) { re_[static_cast<size_t>(i)] = re_[static_cast<size_t>(i)] * re_[static_cast<size_t>(i)] + im_[static_cast<size_t>(i)] * im_[static_cast<size_t>(i)]; im_[static_cast<size_t>(i)] = 0.0; }
  fft(true);  // re_[tau] = N * r(tau)
  const double invN = 1.0 / fftN_;
  // nsdf(tau) = 2 r(tau) / m(tau), m(0) = 2 * sum x^2, m(tau) = m(tau-1) - x[tau-1]^2 - x[W-tau]^2
  double mt = 2.0 * m;
  std::vector<double>& ns = nsdf_;
  // re_ is overwritten by the FFT: read the samples from the ring
  auto xs = [&](int i) { return static_cast<double>(ring_[static_cast<size_t>((widx_ + i) % W)]); };
  for (int tau = 0; tau <= maxLag_ + 1 && tau < W; ++tau) {
    if (tau > 0) mt -= xs(tau - 1) * xs(tau - 1) + xs(W - tau) * xs(W - tau);
    ns[static_cast<size_t>(tau)] = mt > 1e-12 ? 2.0 * re_[static_cast<size_t>(tau)] * invN / mt : 0.0;
  }
  // key maxima: the highest point of every positive lobe after the first negative zero crossing
  int pos = 1, np = 0;
  const int last = std::min(maxLag_ + 1, W - 2);
  while (pos < last && ns[static_cast<size_t>(pos)] > 0.0) ++pos;
  double maxVal = 0.0;
  while (pos < last && np < 255) {
    while (pos < last && ns[static_cast<size_t>(pos)] <= 0.0) ++pos;
    if (pos >= last) break;
    int best = pos;
    while (pos < last && ns[static_cast<size_t>(pos)] > 0.0) { if (ns[static_cast<size_t>(pos)] > ns[static_cast<size_t>(best)]) best = pos; ++pos; }
    if (best >= minLag_ && best <= maxLag_ && best + 1 < W) {
      peaks_[static_cast<size_t>(np++)] = best;
      maxVal = std::max(maxVal, ns[static_cast<size_t>(best)]);
    }
  }
  last_ = {};
  if (np == 0) return;
  int pick = peaks_[0];
  for (int i = 0; i < np; ++i) if (ns[static_cast<size_t>(peaks_[static_cast<size_t>(i)])] >= 0.9 * maxVal) { pick = peaks_[static_cast<size_t>(i)]; break; }
  const double a = ns[static_cast<size_t>(pick - 1)], b = ns[static_cast<size_t>(pick)], c = ns[static_cast<size_t>(pick + 1)];
  const double den = a - 2.0 * b + c;
  double shift = 0.0, peak = b;
  if (den < -1e-12) { shift = std::clamp(0.5 * (a - c) / den, -1.0, 1.0); peak = b - 0.25 * (a - c) * shift; }
  const double hz = sr_ / (pick + shift);
  last_.clarity = static_cast<float>(std::min(peak, 1.0));
  last_.hz = static_cast<float>(hz);
  last_.valid = peak >= cfg_.clarityThreshold && hz >= cfg_.minHz && hz <= cfg_.maxHz;
  if (!last_.valid) last_.hz = 0.0f;
}

std::vector<PitchFrame> PitchDetector::track(const float* x, size_t n, double sampleRate, const PitchDetectorConfig& cfg) {
  PitchDetector d;
  d.prepare(sampleRate, cfg);
  std::vector<PitchFrame> out;
  size_t done = 0;
  while (done < n) {
    const size_t c = std::min<size_t>(static_cast<size_t>(d.cfg_.hop), n - done);
    d.push(x + done, static_cast<int>(c));
    done += c;
    if (c == static_cast<size_t>(d.cfg_.hop) && d.filled_ >= d.cfg_.frame)
      out.push_back({(static_cast<double>(done) - 0.5 * d.cfg_.frame) / sampleRate, d.last_.hz, d.last_.clarity});
  }
  return out;
}

}  // namespace hlas
