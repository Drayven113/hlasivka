#include <cmath>

#include "hlas/analysis/music.h"
#include "hlas/analysis/pitch_detector.h"
#include "hlas/coach.h"
#include "testing.h"

using namespace hlas;
using namespace hlas::coach;

namespace {
constexpr double kHop = 0.005;
constexpr double kTwoPi = 6.283185307179586;
// Frames at 5 ms; contour(t) returns hz (0 = unvoiced).
template <class F> std::vector<PitchFrame> make(double seconds, F contour) {
  std::vector<PitchFrame> v;
  for (double t = 0; t < seconds; t += kHop) { const float hz = static_cast<float>(contour(t)); v.push_back({t, hz, hz > 0 ? 0.97f : 0.1f}); }
  return v;
}
double hzAtCents(double midi, double cents) { return midiToHz(midi + cents / 100.0); }
}  // namespace

TEST(coach_warmup_gate) {
  auto ok = make(61.0, [](double) { return 220.0; });
  CHECK(scoreWarmup(ok).pass);
  CHECK(!scoreWarmup(make(50.0, [](double) { return 220.0; })).pass);  // too short
  auto brk = make(70.0, [](double t) { return (t > 30.0 && t < 30.4) ? 0.0 : 220.0; });  // 400 ms break
  const auto r = scoreWarmup(brk);
  CHECK(!r.pass);
  CHECK_NEAR(r.longestBreakS, 0.4, 0.02);
  CHECK(scoreWarmup(make(70.0, [](double t) { return (t > 30.0 && t < 30.2) ? 0.0 : 220.0; })).pass);  // 200 ms ok
}

TEST(coach_range_percentiles_and_cracks) {
  // Linear glide A2 (45) .. A4 (69) over 24 s: 5th pct ~ 46.2, 95th ~ 67.8.
  auto g = make(24.0, [](double t) { return midiToHz(45.0 + t); });
  auto r = scoreRange(g);
  CHECK(r.ok);
  CHECK_NEAR(r.lowMidi, 46.2, 0.15);
  CHECK_NEAR(r.highMidi, 67.8, 0.15);
  CHECK(r.cracks == 0);
  CHECK(r.lowNote == "A#2");
  // Two octave flips.
  auto c = make(10.0, [](double t) { return t > 3 && t < 3.5 ? 440.0 : 220.0; });
  CHECK(scoreRange(c).cracks == 2);
  // Low clarity frames are ignored.
  auto lo = make(5.0, [](double) { return 220.0; });
  for (auto& p : lo) p.clarity = 0.5f;
  CHECK(!scoreRange(lo).ok);
}

TEST(coach_pitch_match_numbers_and_tiers) {
  const double target = 69.0;
  // +30 cents steady, but the first 150 ms are 200 cents off (must be skipped).
  auto f = make(2.0, [&](double t) { return hzAtCents(target, t < 0.15 ? 200.0 : 30.0); });
  auto r = scorePitchMatch(f, target);
  CHECK(r.ok);
  CHECK_NEAR(r.meanCents, 30.0, 0.5);
  CHECK(r.sdCents < 0.5);
  CHECK(r.tier == Tier::Good);
  CHECK_NEAR(r.score, 100 - 1.6 * 30.0, 1.0);
  auto g = scorePitchMatch(make(2.0, [&](double) { return hzAtCents(target, -10.0); }), target);
  CHECK(g.tier == Tier::Great);
  CHECK(scorePitchMatch(make(2.0, [&](double) { return hzAtCents(target, 45.0); }), target).tier == Tier::Ok);
  CHECK(scorePitchMatch(make(2.0, [&](double) { return hzAtCents(target, 80.0); }), target).tier == Tier::Miss);
  // SD term: +-40 cents square wobble around 0 -> mean 0, SD 40 -> score 100 - 24.
  auto w = scorePitchMatch(make(2.0, [&](double t) { return hzAtCents(target, std::fmod(t, 0.1) < 0.05 ? 40.0 : -40.0); }), target);
  CHECK_NEAR(w.sdCents, 40.0, 2.0);
  CHECK_NEAR(w.score, 100 - 0.6 * w.sdCents, 3.0);
  CHECK(!scorePitchMatch(make(0.1, [&](double) { return 440.0; }), target).ok);
}

TEST(coach_pitch_match_real_detector) {
  const double sr = 48000.0;
  std::vector<float> x(static_cast<size_t>(sr * 1.5));
  const double hz = hzAtCents(60.0, 20.0);  // C4 + 20 cents
  for (size_t i = 0; i < x.size(); ++i) x[i] = static_cast<float>(0.5 * std::sin(kTwoPi * hz * i / sr));
  const auto track = PitchDetector::track(x.data(), x.size(), sr);
  const auto r = scorePitchMatch(track, 60.0);
  CHECK(r.ok);
  CHECK_NEAR(r.meanCents, 20.0, 3.0);
  CHECK(r.sdCents < 3.0);
}

TEST(coach_sustain_sd_drift_vibrato) {
  // Straight tone drifting +10 cents/s over 4 s.
  auto s = scoreSustain(make(4.0, [](double t) { return hzAtCents(69.0, 10.0 * t); }));
  CHECK(s.ok);
  CHECK_NEAR(s.driftCentsPerS, 10.0, 0.3);
  CHECK_NEAR(s.durationS, 4.0, 0.02);
  CHECK(!s.hasVibrato);
  // Vibrato 5.5 Hz, +-30 cents (60 c peak-to-peak), flat otherwise.
  auto v = scoreSustain(make(4.0, [](double t) { return hzAtCents(69.0, 30.0 * std::sin(kTwoPi * 5.5 * t)); }));
  CHECK(v.hasVibrato);
  CHECK_NEAR(v.vibratoRateHz, 5.5, 0.3);
  CHECK_NEAR(v.vibratoExtentCents, 60.0, 10.0);
  CHECK_NEAR(v.sdCents, 30.0 / std::sqrt(2.0), 2.0);
  CHECK_NEAR(v.driftCentsPerS, 0.0, 3.0);
  // Steady straight tone: tiny SD.
  auto st = scoreSustain(make(3.0, [](double) { return 440.0; }));
  CHECK(st.sdCents < 0.1 && !st.hasVibrato);
}

TEST(coach_sustain_vibrato_real_detector) {
  const double sr = 48000.0, f0 = 220.0;
  std::vector<float> x(static_cast<size_t>(sr * 4.0));
  double ph = 0;
  for (size_t i = 0; i < x.size(); ++i) {
    const double t = i / sr, cents = 30.0 * std::sin(kTwoPi * 5.5 * t);
    ph += kTwoPi * f0 * std::exp2(cents / 1200.0) / sr;
    x[i] = static_cast<float>(0.5 * std::sin(ph));
  }
  const auto r = scoreSustain(PitchDetector::track(x.data(), x.size(), sr));
  CHECK(r.ok);
  CHECK_NEAR(r.vibratoRateHz, 5.5, 0.3);
  CHECK_NEAR(r.vibratoExtentCents, 60.0, 10.0);
}

TEST(coach_mpt_bridges_short_gaps_only) {
  auto bridged = make(10.0, [](double t) { return (t >= 4.0 && t < 4.1) ? 0.0 : 220.0; });  // 100 ms gap
  CHECK_NEAR(maxPhonationTimeS(bridged), 10.0, 0.02);
  auto split = make(10.0, [](double t) { return (t >= 4.0 && t < 4.4) ? 0.0 : 220.0; });  // 400 ms gap
  CHECK_NEAR(maxPhonationTimeS(split), 5.6, 0.03);  // longer side: 4.4 .. 10
  CHECK(maxPhonationTimeS({}) == 0.0);
}

TEST(coach_speaking_and_expressiveness) {
  // +-2 semitone square wobble around 110 Hz-ish.
  auto flat = make(10.0, [](double t) { return midiToHz(45.0 + (std::fmod(t, 1.0) < 0.5 ? 0.5 : -0.5)); });
  auto lively = make(10.0, [](double t) { return midiToHz(45.0 + (std::fmod(t, 1.0) < 0.5 ? 2.0 : -2.0)); });
  const auto b = speakingStats(flat), n = speakingStats(lively);
  CHECK(b.ok && n.ok);
  CHECK_NEAR(b.medianHz, midiToHz(45.0), 8.0);
  CHECK_NEAR(b.sdSemitones, 0.5, 0.02);
  CHECK_NEAR(n.sdSemitones, 2.0, 0.05);
  CHECK_NEAR(n.rangeSemitones, 4.0, 0.2);
  const auto e = expressiveness(n, b);
  CHECK(e.ok);
  CHECK_NEAR(e.sdRatio, 4.0, 0.2);
  CHECK_NEAR(e.rangeRatio, 4.0, 0.3);
  CHECK(!expressiveness(n, SpeakingStats{}).ok);
  CHECK(!speakingStats(make(0.05, [](double) { return 200.0; })).ok);
}

TEST(coach_take_compare) {
  const std::vector<MelodyNote> mel = {{0.0, 1.0, 60.0}, {1.0, 2.0, 64.0}, {2.0, 3.0, 67.0}};
  const double cents[3] = {0.0, 20.0, 80.0};
  auto exact = make(3.0, [&](double t) { const int k = static_cast<int>(t); return hzAtCents(mel[k].midi, cents[k]); });
  auto good = make(3.0, [&](double t) { const int k = static_cast<int>(t); return hzAtCents(mel[k].midi, 0.0); });
  const auto cmp = takeCompare(exact, good, mel);
  CHECK(cmp.a.notes.size() == 3);
  CHECK_NEAR(cmp.a.notes[0].meanCents, 0.0, 0.5);
  CHECK_NEAR(cmp.a.notes[1].meanCents, 20.0, 0.5);
  CHECK_NEAR(cmp.a.notes[2].meanCents, 80.0, 0.5);
  CHECK_NEAR(cmp.a.notes[1].pctWithin50, 100.0, 0.1);
  CHECK_NEAR(cmp.a.notes[2].pctWithin50, 0.0, 0.1);
  CHECK_NEAR(cmp.a.pctWithin50, 200.0 / 3.0, 1.0);
  CHECK_NEAR(cmp.b.pctWithin50, 100.0, 0.1);
  // A note nobody sang.
  CHECK(scoreTake({}, mel).notes[0].voicedFrames == 0);
}

TEST(coach_personal_bests_update) {
  PersonalBests b;
  SessionRecord s; s.exercise = "S3"; s.score = 70;
  CHECK(updatePersonalBests(b, s) == kBestPitch);
  s.score = 65; CHECK(updatePersonalBests(b, s) == 0);
  s.score = 80; CHECK(updatePersonalBests(b, s) == kBestPitch && b.bestPitchScore == 80);
  SessionRecord u; u.exercise = "S6"; u.sdCents = 12;
  CHECK(updatePersonalBests(b, u) == kBestSustain);
  u.sdCents = 15; CHECK(updatePersonalBests(b, u) == 0);
  u.sdCents = 9; CHECK(updatePersonalBests(b, u) == kBestSustain && b.bestSustainSd == 9);
  SessionRecord m; m.exercise = "S7"; m.mptS = 18;
  CHECK(updatePersonalBests(b, m) == kBestMpt);
  m.mptS = 17; CHECK(updatePersonalBests(b, m) == 0);
  SessionRecord r; r.exercise = "S2"; r.lowMidi = 48; r.highMidi = 72;
  CHECK(updatePersonalBests(b, r) == kBestRange);
  r.lowMidi = 50; r.highMidi = 70; CHECK(updatePersonalBests(b, r) == 0);   // narrower
  r.lowMidi = 45; r.highMidi = 72; CHECK(updatePersonalBests(b, r) == kBestRange && b.lowMidi == 45);
  SessionRecord o; o.exercise = "S7"; o.mptS = 99; o.score = 100;  // other ids never touch unrelated bests
  o.exercise = "T1"; CHECK(updatePersonalBests(b, o) == 0);
}

TEST(coach_week_sessions) {
  std::vector<SessionRecord> h(4);
  h[0].dateIso = "2026-12-07T09:00:00Z";
  h[1].dateIso = "2026-12-01T10:00:00Z";  // 6 d 2 h before
  h[2].dateIso = "2026-11-30T10:00:00Z";  // 7 d 2 h: out
  h[3].dateIso = "garbage";
  CHECK(countWeekSessions(h, "2026-12-07T12:00:00Z") == 2);
  CHECK(countWeekSessions(h, "nope") == 0);
  CHECK(countWeekSessions(h, "2027-01-02T00:00:00Z") == 0);  // month/year rollover works
}

TEST(coach_json_roundtrip) {
  std::vector<SessionRecord> v(2);
  v[0].exercise = "S3"; v[0].dateIso = "2026-12-07T10:00:00Z"; v[0].score = 83.5; v[0].targetMidi = 69; v[0].meanCents = -12.25; v[0].sdCents = 8.5;
  v[1].exercise = "S2"; v[1].lowMidi = 45.5; v[1].highMidi = 70; v[1].cracks = 3; v[1].dateIso = "x\"y\n";
  std::vector<SessionRecord> r;
  CHECK(sessionsFromJson(sessionsToJson(v), r));
  CHECK(r.size() == 2);
  CHECK(r[0].exercise == "S3" && r[0].dateIso == v[0].dateIso);
  CHECK_NEAR(r[0].score, 83.5, 1e-6); CHECK_NEAR(r[0].meanCents, -12.25, 1e-6);
  CHECK(r[1].cracks == 3 && r[1].dateIso == v[1].dateIso);
  CHECK_NEAR(r[1].lowMidi, 45.5, 1e-6);
  std::vector<SessionRecord> keep(1);
  CHECK(!sessionsFromJson("{\"sessions\": [1]}", keep) && keep.size() == 1);
  CHECK(!sessionsFromJson("not json", keep));
  CHECK(!sessionsFromJson("{}", keep));

  PersonalBests b; b.bestPitchScore = 91; b.bestSustainSd = 7.5; b.bestMptS = 22.25; b.lowMidi = 45; b.highMidi = 72; b.weekSessions = 4;
  PersonalBests b2;
  CHECK(bestsFromJson(bestsToJson(b), b2));
  CHECK(b2.bestPitchScore == 91 && b2.bestSustainSd == 7.5 && b2.bestMptS == 22.25 && b2.highMidi == 72 && b2.weekSessions == 4);
  CHECK(bestsFromJson("{}", b2) && b2.bestPitchScore == 0);
  CHECK(!bestsFromJson("[", b2));
}
