#include <algorithm>
#include <cmath>
#include <vector>

#include "dsp_test_util.h"
#include "hlas/analysis/pitch_detector.h"
#include "hlas/fx/effects_rack.h"
#include "hlas/fx/reverb.h"
#include "hlas/fx/voice_fx.h"
#include "hlas/voice_chain.h"
#include "testing.h"

using namespace hlas;
using namespace dsptest;

namespace {
bool finiteAll(const std::vector<float>& v) { for (float x : v) if (!std::isfinite(x)) return false; return true; }
double medianHz(const std::vector<float>& x, double t0, double t1) {
  auto fr = PitchDetector::track(x.data(), x.size(), kSr);
  std::vector<double> v;
  for (auto& f : fr) if (f.timeS >= t0 && f.timeS <= t1 && f.hz > 0) v.push_back(f.hz);
  if (v.empty()) return 0.0;
  std::sort(v.begin(), v.end());
  return v[v.size() / 2];
}
}  // namespace

TEST(autotune_snaps_450hz_to_a440_c_major) {
  EffectsRack r;
  r.prepare(kSr, 480);
  EffectsParams p;
  p.autotune.on = true; p.autotune.key = 0; p.autotune.scale = AutotuneScale::Major;
  p.autotune.retuneMs = 0.0f; p.autotune.amount = 1.0f;
  r.setParams(p);
  auto x = sine(450.0, 0.5, 144000);
  for (size_t i = 0; i < x.size(); i += 480) r.process(x.data() + i, 480);
  CHECK_NEAR(medianHz(x, 2.0, 2.9), 440.0, 5.0);
  CHECK(r.meters.voiced.load());
  CHECK_NEAR(r.meters.detectedCents.load(), 39.0, 5.0);  // 450 Hz is A4 + 39 cents
}

TEST(autotune_amount_zero_and_off_leave_pitch) {
  EffectsRack r;
  r.prepare(kSr, 480);
  EffectsParams p;
  p.autotune.on = true; p.autotune.scale = AutotuneScale::Major; p.autotune.retuneMs = 0.0f; p.autotune.amount = 0.0f;
  r.setParams(p);
  auto x = sine(450.0, 0.5, 96000);
  for (size_t i = 0; i < x.size(); i += 480) r.process(x.data() + i, 480);
  CHECK_NEAR(medianHz(x, 1.3, 1.9), 450.0, 5.0);
}

TEST(rack_pitch_effect_and_harmonizer) {
  EffectsRack r;
  r.prepare(kSr, 480);
  EffectsParams p;
  p.pitch.on = true; p.pitch.semitones = 12.0f;
  r.setParams(p);
  auto x = sine(220.0, 0.5, 96000);
  for (size_t i = 0; i < x.size(); i += 480) r.process(x.data() + i, 480);
  CHECK_NEAR(medianHz(x, 1.3, 1.9), 440.0, 5.0);
  // harmonizer: A3 sung in C major, voice 1 a third up (C4 = 261.6 Hz) must show up as a spectral line
  r.reset();
  EffectsParams h;
  h.autotune.scale = AutotuneScale::Major;
  h.harmonizer.on = true; h.harmonizer.voices[0] = {true, 2, 0.0f};
  r.setParams(h);
  auto y = sine(220.0, 0.4, 144000);
  for (size_t i = 0; i < y.size(); i += 480) r.process(y.data() + i, 480);
  const double toneHarm = toneDb(y, 261.63, 100000, 104800), toneLead = toneDb(y, 220.0, 100000, 104800);
  CHECK(toneHarm > toneLead - 6.0);  // a 220 Hz lead + a third (C4)
  CHECK(toneHarm > -20.0);
}

TEST(rack_latency_constant_and_dry_when_off) {
  EffectsRack r;
  r.prepare(kSr, 256);
  const int L = r.latencySamples();
  CHECK(L > 1000);
  EffectsParams off;
  r.setParams(off);
  std::vector<float> x(L + 3000, 0.0f);
  x[50] = 0.7f;
  auto y = x;
  for (size_t i = 0; i < x.size(); i += 100) r.process(y.data() + i, int(std::min<size_t>(100, x.size() - i)));
  CHECK_NEAR(y[50 + L], 0.7f, 1e-6);
  EffectsParams all;
  all.pitch.on = all.autotune.on = all.reverb.on = true; all.harmonizer.on = true;
  all.harmonizer.voices[0].on = true; all.voiceFx.type = VoiceFxType::Demon;
  r.setParams(all);
  CHECK(r.latencySamples() == L);
}

TEST(rack_toggling_everything_in_random_blocks_stays_finite) {
  EffectsRack r;
  r.prepare(kSr, 512);
  auto x = sine(200.0, 0.3, 48000 * 6);
  uint32_t s = 7;
  size_t pos = 0;
  int step = 0;
  while (pos < x.size()) {
    s = s * 1664525u + 1013904223u;
    const int n = 1 + int((s >> 8) % 700);  // exceeds maxBlock sometimes: the rack chunks
    const int c = int(std::min<size_t>(size_t(n), x.size() - pos));
    if (pos / 24000 != size_t(step)) {
      step = int(pos / 24000);
      EffectsParams p;
      p.pitch.on = step % 2 == 0; p.pitch.semitones = float(step % 5) - 2.0f;
      p.autotune.on = step % 3 == 0; p.autotune.scale = AutotuneScale::Minor;
      p.harmonizer.on = step % 4 < 2; p.harmonizer.voices[0].on = true; p.harmonizer.voices[1].on = step % 2 == 1;
      p.reverb.on = step % 2 == 1;
      p.voiceFx.type = static_cast<VoiceFxType>(step % 7);
      r.setParams(p);
    }
    r.process(x.data() + pos, c);
    pos += size_t(c);
  }
  CHECK(finiteAll(x));
  CHECK(peak(x, 0, int(x.size())) < 8.0);
}

TEST(reverb_decays_50db_within_1_5x_size_all_types) {
  for (ReverbType t : {ReverbType::Room, ReverbType::Hall, ReverbType::Plate}) {
    for (float size : {0.5f, 1.2f, 3.0f}) {
      Reverb rv;
      rv.prepare(kSr, 480);
      EffectsParams::Reverb p;
      p.on = true; p.type = t; p.sizeS = size; p.mix = 1.0f; p.preDelayMs = 0.0f; p.damping = 0.5f;
      rv.setParams(p);
      const int n = int(kSr * (size * 1.5 + 0.6));
      std::vector<float> x(n, 0.0f);
      x[0] = 1.0f;
      for (int i = 0; i < n; i += 480) rv.process(x.data() + i, std::min(480, n - i));
      CHECK(finiteAll(x));
      const int win = int(0.02 * kSr);
      double pk = 0;
      for (int i = 0; i + win < n; i += win) pk = std::max(pk, rms(x, i, i + win));
      const int tailStart = int(kSr * size * 1.4);
      const double tail = rms(x, tailStart, tailStart + win);
      CHECK(db(pk) - db(tail) >= 50.0);
      CHECK(db(pk) > -40.0);  // audible tail, not silence
    }
  }
}

TEST(reverb_off_is_transparent_and_switching_off_fades_tail) {
  Reverb rv;
  rv.prepare(kSr, 480);
  EffectsParams::Reverb p;
  auto x = sine(300.0, 0.4, 4800);
  auto y = x;
  rv.setParams(p);  // off
  rv.process(y.data(), int(y.size()));
  CHECK(y == x);
  p.on = true; p.mix = 0.5f;
  rv.setParams(p);
  auto z = noise(0.3, 9600);
  rv.process(z.data(), int(z.size()));
  p.on = false;
  rv.setParams(p);
  std::vector<float> sil(9600, 0.0f);
  rv.process(sil.data(), int(sil.size()));
  CHECK(finiteAll(sil));
  CHECK(rms(sil, 4800, 9600) == 0.0);  // tail gone after the 50 ms ramp
}

TEST(voice_fx_all_types_finite_and_radio_cuts_lows) {
  for (int t = 1; t <= 6; ++t) {
    VoiceFx fx;
    fx.prepare(kSr, 480);
    EffectsParams::VoiceFx p;
    p.type = static_cast<VoiceFxType>(t); p.amount = 1.0f;
    fx.setParams(p);
    auto x = sine(400.0, 0.3, 24000);
    auto n2 = noise(0.1, 24000);
    for (int i = 0; i < 24000; ++i) x[i] += n2[i];
    const auto src = x;
    for (int i = 0; i < 24000; i += 480) fx.process(x.data() + i, 480, src.data() + i);
    CHECK(finiteAll(x));
    CHECK(rms(x, 4800, 24000) > 0.01);
    CHECK(peak(x, 0, 24000) < 4.0);
  }
  VoiceFx radio;
  radio.prepare(kSr, 480);
  EffectsParams::VoiceFx p;
  p.type = VoiceFxType::Radio; p.amount = 1.0f;
  radio.setParams(p);
  auto lo = sine(100.0, 0.3, 48000), mid = sine(1000.0, 0.3, 48000);
  for (int i = 0; i < 48000; i += 480) { radio.process(lo.data() + i, 480, nullptr); }
  radio.reset();
  for (int i = 0; i < 48000; i += 480) { radio.process(mid.data() + i, 480, nullptr); }
  CHECK(toneDb(lo, 100.0, 24000, 48000) < toneDb(sine(100.0, 0.3, 48000), 100.0, 24000, 48000) - 12.0);
  CHECK(toneDb(mid, 1000.0, 24000, 48000) > toneDb(lo, 100.0, 24000, 48000) + 12.0);
}

TEST(chain_with_effects_has_constant_latency_and_bypass_alignment) {
  VoiceChain c;
  c.prepare(kSr, 480);
  ChainParams p;
  const int L0 = c.latencySamples();
  p.effects.reverb.on = p.effects.pitch.on = p.effects.autotune.on = true;
  c.setParams(p);
  CHECK(c.latencySamples() == L0);
  CHECK(L0 >= c.latencySamples());
  auto x = sine(300.0, 0.3, 48000);
  for (int i = 0; i < 48000; i += 480) c.process(x.data() + i, 480);
  CHECK(finiteAll(x));
}
