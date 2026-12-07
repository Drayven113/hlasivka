// Every block must give the same output for block sizes 1, 7 and 1024 (and one big call).
#include <algorithm>
#include <functional>

#include "dsp_test_util.h"
#include "hlas/dsp/compressor.h"
#include "hlas/dsp/deesser.h"
#include "hlas/dsp/denoiser.h"
#include "hlas/dsp/deplosive.h"
#include "hlas/dsp/biquad.h"
#include "hlas/dsp/gate.h"
#include "hlas/dsp/limiter.h"
#include "hlas/dsp/loudness_meter.h"
#include "hlas/dsp/parametric_eq.h"
#include "hlas/dsp/saturation.h"
#include "testing.h"

using namespace dsptest;

namespace {
std::vector<float> testSignal() {  // speech-ish mix: loud/quiet low, mid and high content, bursts
  auto x = sine(150.0, 0.4, 14400);
  const auto b = sine(5800.0, 0.3, 14400), c = noise(0.05, 14400, 3);
  for (int i = 0; i < 14400; ++i) {
    x[i] += ((i / 2400) % 2 ? b[i] : 0.0f) + c[i];
    if (i >= 7200 && i < 8000) x[i] *= 6.0f;  // peak burst for the limiter
  }
  return x;
}

template <class B, class Setup>
void identicalAcrossBlockSizes(const char* what, Setup setup) {
  const auto in = testSignal();
  std::vector<std::vector<float>> outs;
  for (const int chunk : {int(in.size()), 1, 7, 1024}) {
    B b; b.prepare(kSr, kMaxBlock); setup(b);
    auto y = in;
    run(b, y, chunk);
    outs.push_back(y);
  }
  for (size_t k = 1; k < outs.size(); ++k) {
    double maxDiff = 0;
    for (size_t i = 0; i < in.size(); ++i) maxDiff = std::max(maxDiff, double(std::fabs(outs[k][i] - outs[0][i])));
    if (maxDiff > 1e-6) std::printf("  (%s chunk variant %zu maxDiff %g)\n", what, k, maxDiff);
    CHECK(maxDiff <= 1e-6);
  }
}
}  // namespace

TEST(blocks_identical_for_any_block_size) {
  identicalAcrossBlockSizes<hlas::Biquad>("biquad", [](hlas::Biquad& b) { b.setPeaking(2000, 5, 1.0); });
  identicalAcrossBlockSizes<hlas::Gate>("gate", [](hlas::Gate& g) { g.setThresholdDb(-30); });
  identicalAcrossBlockSizes<hlas::Compressor>("comp", [](hlas::Compressor& c) { c.setThresholdDb(-24); });
  identicalAcrossBlockSizes<hlas::Limiter>("limiter", [](hlas::Limiter&) {});
  identicalAcrossBlockSizes<hlas::DeEsser>("deesser", [](hlas::DeEsser& d) { d.setThresholdDb(-35); });
  identicalAcrossBlockSizes<hlas::DePlosive>("deplosive", [](hlas::DePlosive&) {});
  identicalAcrossBlockSizes<hlas::ParametricEq>("eq", [](hlas::ParametricEq& e) { e.prepare(kSr, kMaxBlock); e.setHpf(100); e.setPeak(1, {3000, 4, 1.2f, true}); });
  identicalAcrossBlockSizes<hlas::Saturation>("saturation", [](hlas::Saturation& s) { s.setDriveDb(10); s.setMix(0.5f); });
  identicalAcrossBlockSizes<hlas::Denoiser>("denoiser", [](hlas::Denoiser& d) { d.setAmount(0.8f); });
}

TEST(loudness_meter_block_size_independent) {
  const auto in = testSignal();
  double m[3];
  int k = 0;
  for (const int chunk : {1, 100, 1024}) {
    hlas::LoudnessMeter l; l.prepare(kSr, kMaxBlock);
    auto y = in;
    run(l, y, chunk);
    m[k++] = l.momentaryLufs();
  }
  CHECK_NEAR(m[0], m[1], 0.01);
  CHECK_NEAR(m[0], m[2], 0.01);
}
