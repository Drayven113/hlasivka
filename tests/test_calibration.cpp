#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "dsp_test_util.h"
#include "hlas/calibration.h"
#include "hlas/dsp/parametric_eq.h"
#include "hlas/dsp/spectral_noise_reducer.h"
#include "hlas/profile_json.h"
#include "signals.h"
#include "testing.h"

using namespace hlas;

namespace {
constexpr double kSr = 48000.0;

void add(Calibrator& c, CalibStep s, const std::vector<float>& x) { c.addAudio(s, x.data(), x.size()); }

std::vector<float> speech(double secs, double peakDb, double noiseDb, uint32_t seed = 7) {
  sig::SpeechOpts o; o.seconds = secs; o.peakDb = peakDb; o.noiseDb = noiseDb; o.seed = seed;
  return sig::speechLike(o);
}

// Level + Silence + Reading (+ optional extra steps) with a -60 dBFS noise floor and speech peaks at peakDb.
Calibrator basic(double peakDb, ProfileKind kind = ProfileKind::Speaking, double noiseDb = -60.0) {
  Calibrator c;
  ChainParams base;
  c.begin(kSr, kind, base);
  add(c, CalibStep::Level, speech(3, peakDb, noiseDb, 3));
  add(c, CalibStep::Silence, dsptest::gaussNoise(std::pow(10.0, noiseDb / 20.0), int(5 * kSr), 11));
  add(c, CalibStep::Reading, speech(15, peakDb, noiseDb, 5));
  return c;
}

double eqDb(const ChainParams::Eq& e, double f) {
  ParametricEq q;
  q.prepare(kSr, 1);
  q.setHpf(e.hpfHz);
  q.setLowShelf({e.lowShelf.freq, e.lowShelf.gainDb, 0.707f, true});
  for (int i = 0; i < ParametricEq::kPeaks; ++i) q.setPeak(i, {e.bands[i].freq, e.bands[i].gainDb, e.bands[i].q, e.bands[i].on});
  q.setHighShelf({e.highShelf.freq, e.highShelf.gainDb, 0.707f, true});
  return q.responseDb(f);
}
bool contains(const std::string& s, const char* sub) { return s.find(sub) != std::string::npos; }
}  // namespace

TEST(calib_third_octave_ltas_of_tone_and_gating) {
  ThirdOctaveAnalyzer a(kSr);
  auto x = dsptest::sine(1000.0, std::sqrt(2.0) * 0.1, int(2 * kSr));  // -20 dBFS RMS
  a.add(x.data(), x.size());
  const auto b = a.bandsDb();
  CHECK_NEAR(b[13], -20.0, 0.3);  // 1 kHz band holds the tone
  CHECK(b[10] < -60.0f && b[16] < -60.0f);
  ThirdOctaveAnalyzer g(kSr);
  g.add(x.data(), x.size(), [](float rmsDb) { return rmsDb > -10.0f; });  // gate rejects every frame
  CHECK(g.frames() == 0);
}

TEST(calib_noise_floor_sets_gate) {
  Calibrator c = basic(-12.0);
  CHECK(c.finishStep(CalibStep::Silence).ok);
  const auto r = c.compute();
  CHECK_NEAR(r.m.noiseFloorDb, -60.0, 1.0);
  CHECK_NEAR(r.params.input.gainDb, 0.0, 1.0);
  CHECK_NEAR(r.params.gate.thresholdDb, -52.0, 2.0);
  CHECK_NEAR(r.params.gate.rangeDb, 25.0, 1e-6);
  CHECK(r.noiseProfile.size() == size_t(SpectralNoiseReducer::kBins));
}

TEST(calib_input_gain_targets_minus_12) {
  Calibrator c = basic(-24.0);
  const auto r = c.compute();
  CHECK_NEAR(r.params.input.gainDb, 12.0, 1.0);
  // the gate follows the input gain: -60 floor + 12 dB gain + 8 dB
  CHECK_NEAR(r.params.gate.thresholdDb, -40.0, 2.0);
}

TEST(calib_snr_mapping) {
  CHECK_NEAR(denoiseAmountForSnr(60.0f), 0.3, 1e-6);
  CHECK_NEAR(denoiseAmountForSnr(45.0f), 0.3, 1e-6);
  CHECK_NEAR(denoiseAmountForSnr(32.5f), 0.65, 1e-5);
  CHECK_NEAR(denoiseAmountForSnr(20.0f), 1.0, 1e-6);
  CHECK_NEAR(denoiseAmountForSnr(5.0f), 1.0, 1e-6);
  // a noisy room maps to a stronger denoise than a quiet one
  Calibrator quiet = basic(-12.0, ProfileKind::Speaking, -75.0), noisy = basic(-12.0, ProfileKind::Speaking, -40.0);
  const auto rq = quiet.compute(), rn = noisy.compute();
  CHECK(rn.m.snrDb < rq.m.snrDb);
  CHECK(rn.params.denoise.amount > rq.params.denoise.amount);
  CHECK_NEAR(rn.params.denoise.amount, denoiseAmountForSnr(rn.m.snrDb), 1e-6);
}

TEST(calib_boomy_200hz_gets_cut) {
  Calibrator c;
  ChainParams base;
  c.begin(kSr, ProfileKind::Speaking, base);
  auto lvl = speech(3, -12, -60, 3), rd = speech(15, -12, -60, 5);
  sig::peaking(lvl, 200.0, 6.0, 1.0); sig::peaking(rd, 200.0, 6.0, 1.0);
  add(c, CalibStep::Level, lvl);
  add(c, CalibStep::Silence, dsptest::gaussNoise(0.001, int(5 * kSr), 11));
  add(c, CalibStep::Reading, rd);
  const auto r = c.compute();
  const auto r0 = basic(-12.0).compute();  // the same voice without the boost
  double mn = 100.0, rel = 100.0;
  for (double f : {160.0, 200.0, 250.0, 315.0}) {
    mn = std::min(mn, eqDb(r.params.eq, f));
    rel = std::min(rel, eqDb(r.params.eq, f) - eqDb(r0.params.eq, f));
  }
  std::printf("  boomy: min EQ 160-315 Hz %.2f dB (%.2f dB vs unboosted), mud excess %.2f dB\n", mn, rel, r.m.mudExcessDb);
  CHECK(mn <= -3.0);
  CHECK(rel <= -2.5);
  // total boost cap and per-band clamp
  for (double f = 40.0; f < 16000.0; f *= 1.05) CHECK(eqDb(r.params.eq, f) <= 8.1);
  for (const auto& b : r.params.eq.bands) CHECK(std::fabs(b.gainDb) <= 6.0f);
}

TEST(calib_sibilance_centre_5k) {
  Calibrator c = basic(-12.0);
  add(c, CalibStep::Sibilance, sig::sibilance(6.0, 5000.0, -12.0, -60.0));
  CHECK(c.finishStep(CalibStep::Sibilance).ok);
  const auto r = c.compute();
  std::printf("  sibilance %.0f Hz, threshold %.1f dB\n", r.params.deesser.freqHz, r.params.deesser.thresholdDb);
  CHECK_NEAR(r.params.deesser.freqHz, 5000.0, 750.0);
  CHECK(r.params.deesser.on);
}

TEST(calib_retry_messages) {
  Calibrator c;
  c.begin(kSr, ProfileKind::Speaking, ChainParams{});
  add(c, CalibStep::Level, speech(3, -0.1, -60));  // clipping
  auto r = c.finishStep(CalibStep::Level);
  CHECK(!r.ok && contains(r.messageCs, "Ztlum"));
  add(c, CalibStep::Level, speech(3, -40, -80));  // too quiet (the clipped take was discarded)
  r = c.finishStep(CalibStep::Level);
  CHECK(!r.ok && contains(r.messageCs, "Přidej gain"));
  add(c, CalibStep::Level, speech(3, -12, -60));
  CHECK(c.finishStep(CalibStep::Level).ok);

  add(c, CalibStep::Silence, speech(5, -20, -60));  // talking during the silence step
  r = c.finishStep(CalibStep::Silence);
  CHECK(!r.ok && !r.messageCs.empty());
  add(c, CalibStep::Silence, dsptest::gaussNoise(0.001, int(5 * kSr), 11));
  CHECK(c.finishStep(CalibStep::Silence).ok);

  auto shortRead = speech(2.5, -12, -60);
  shortRead.resize(size_t(20 * kSr), 0.0f);
  add(c, CalibStep::Reading, shortRead);  // 20 s take, only ~2.5 s of speech
  r = c.finishStep(CalibStep::Reading);
  CHECK(!r.ok && contains(r.messageCs, "5 s"));
  add(c, CalibStep::Reading, speech(15, -12, -60, 5));
  r = c.finishStep(CalibStep::Reading);
  CHECK(r.ok);

  add(c, CalibStep::Range, sig::glide(200, 215, 6, -12, -70));  // ~1 semitone
  r = c.finishStep(CalibStep::Range);
  CHECK(!r.ok && contains(r.messageCs, "půltónů"));
  add(c, CalibStep::Range, sig::glide(98, 392, 8, -12, -70));  // G2 -> G4
  r = c.finishStep(CalibStep::Range);
  CHECK(r.ok);
  CHECK(r.metrics["highMidi"] - r.metrics["lowMidi"] > 18.0f);
}

TEST(calib_full_run_explains_and_clamps) {
  for (ProfileKind kind : {ProfileKind::Speaking, ProfileKind::Singing}) {
    Calibrator c = basic(-18.0, kind, -55.0);
    add(c, CalibStep::Sibilance, sig::sibilance(6.0, 6000.0, -18.0, -55.0));
    add(c, CalibStep::Plosives, sig::plosives(4.0, -10.0, -55.0));
    if (kind == ProfileKind::Singing) add(c, CalibStep::Range, sig::glide(98, 392, 8, -18, -55));
    const auto r = c.compute();
    ChainParams cl = r.params;
    clampParams(cl);
    CHECK(cl == r.params);
    CHECK(r.explanationCs.size() >= 4 && r.explanationCs.size() <= 7);
    std::string all;
    for (const auto& s : r.explanationCs) { CHECK(!s.empty()); all += s + "\n"; }
    CHECK(contains(all, "\xE2\x88\x92"));  // Unicode minus
    CHECK(contains(all, "Sykavky") && contains(all, "LUFS") && contains(all, "Gate"));
    for (size_t i = 0; i + 1 < all.size(); ++i) CHECK(!(all[i] == '-' && all[i + 1] >= '0' && all[i + 1] <= '9'));  // no ASCII minus numbers
    CHECK(!contains(all, "."  "0") && !contains(all, "nan") && !contains(all, "inf"));
    std::printf("  [%s]\n%s", kind == ProfileKind::Singing ? "Zpěv" : "Mluvení", all.c_str());
    const float target = kind == ProfileKind::Singing ? -18.0f : -16.0f;
    CHECK_NEAR(r.params.output.targetLufs, target, 1e-6);
    CHECK_NEAR(r.m.verifiedLufs, target, 1.5);
    CHECK(r.m.verifiedPeakDb <= -0.9f);
    CHECK_NEAR(r.params.limiter.ceilingDb, -1.0, 1e-6);
    CHECK(r.params.comp.ratio >= 1.0f && r.params.comp.ratio <= 8.0f);
    CHECK(r.params.deplosive.on && r.params.deplosive.thresholdDb < 0.0f);
    if (kind == ProfileKind::Singing) {
      CHECK(r.m.lowMidi > 40.0f && r.m.highMidi > r.m.lowMidi + 18.0f);
      CHECK(contains(all, "rozsah"));
      CHECK(r.params.eq.hpfHz >= 50.0f && r.params.eq.hpfHz <= 120.0f);
    } else {
      CHECK(r.params.eq.hpfHz >= 90.0f && r.params.eq.hpfHz <= 120.0f);
    }
  }
}

TEST(calib_compute_is_deterministic) {
  Calibrator c = basic(-20.0);
  add(c, CalibStep::Sibilance, sig::sibilance(4.0, 6000.0, -20.0, -60.0));
  const auto a = c.compute(), b = c.compute();
  CHECK(a.params == b.params);
  CHECK(a.explanationCs == b.explanationCs);
  CHECK(a.noiseProfile == b.noiseProfile);
}

TEST(calib_format_cs) {
  CHECK(formatCs(-5.25, 1) == "\xE2\x88\x92" "5,3" || formatCs(-5.25, 1) == "\xE2\x88\x92" "5,2");
  CHECK(formatCs(5.2, 1) == "5,2");
  CHECK(formatCs(-0.01, 1) == "0,0");
  CHECK(formatCs(-16.0, 0) == "\xE2\x88\x92" "16");
}
