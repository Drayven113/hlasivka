#include "hlas/calibration.h"
#include "hlas/lang.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "hlas/analysis/music.h"
#include "hlas/analysis/pitch_detector.h"
#include "hlas/dsp/biquad.h"
#include "hlas/dsp/loudness_meter.h"
#include "hlas/dsp/parametric_eq.h"
#include "hlas/dsp/spectral_noise_reducer.h"
#include "hlas/voice_chain.h"

namespace hlas {
namespace {

constexpr float kNone = -120.0f;
constexpr float kPeakTargetDb = -12.0f;     // speech peaks after input gain
constexpr float kActiveAboveFloorDb = 10.0f;  // active speech = frame RMS > noise floor + 10 dB
constexpr float kPeakQ = 1.4f;              // ~1 octave wide EQ moves
constexpr float kLowShelfHz = 150.0f, kHighShelfHz = 8000.0f;
constexpr float kMaxBandDb = 6.0f, kMaxBoostDb = 8.0f;

float toDb(double lin) { return static_cast<float>(20.0 * std::log10(lin > 1e-9 ? lin : 1e-9)); }

// Percentile (0..100) with linear interpolation; kNone when empty.
float pct(std::vector<float> v, double p) {
  if (v.empty()) return kNone;
  std::sort(v.begin(), v.end());
  const double pos = p / 100.0 * static_cast<double>(v.size() - 1);
  const size_t i = static_cast<size_t>(pos);
  const double f = pos - static_cast<double>(i);
  return i + 1 < v.size() ? static_cast<float>(v[i] * (1.0 - f) + v[i + 1] * f) : v[i];
}

struct Frames { std::vector<float> rmsDb, peakDb; };
Frames frames(const std::vector<float>& x, double sr, double lenS = 0.02, double hopS = 0.02) {
  Frames f;
  const size_t len = static_cast<size_t>(lenS * sr), hop = static_cast<size_t>(hopS * sr);
  for (size_t s = 0; len > 0 && s + len <= x.size(); s += hop) {
    double ss = 0.0; float pk = 0.0f;
    for (size_t i = s; i < s + len; ++i) { ss += double(x[i]) * x[i]; pk = std::max(pk, std::fabs(x[i])); }
    f.rmsDb.push_back(toDb(std::sqrt(ss / len)));
    f.peakDb.push_back(toDb(pk));
  }
  return f;
}

std::vector<float> concat(const std::vector<float>& a, const std::vector<float>& b) {
  std::vector<float> r(a);
  r.insert(r.end(), b.begin(), b.end());
  return r;
}

// Sibilance: frames whose 3-10 kHz energy exceeds the 80 Hz-1 kHz energy; per frame the loudest 1/12-octave bin
// in 3-10 kHz, median over frames. Level = mean power above 0.75 x centre (what the de-esser detector hears).
struct Sib { float hz = 0.0f, levelDb = kNone; int frames = 0; };
Sib analyzeSibilance(const std::vector<float>& x, double sr, float floorDb) {
  const double binHz = sr / Stft::kFft;
  auto bandSum = [&](const float* p, double lo, double hi) {
    double s = 0.0;
    for (int k = static_cast<int>(std::ceil(lo / binHz)); k < Stft::kBins && k * binHz < hi; ++k) s += p[k];
    return s;
  };
  std::vector<float> peaks;
  std::vector<std::vector<float>> kept;
  Stft::forEach(x.data(), x.size(), [&](const float* p, size_t, float rmsDb) {
    if (rmsDb < floorDb + kActiveAboveFloorDb) return;
    if (bandSum(p, 3000, 10000) <= bandSum(p, 80, 1000)) return;
    double best = -1.0, bestHz = 0.0;
    for (int i = 0; i < 21; ++i) {  // 3000 * 2^(21/12) = 10.1 kHz
      const double lo = 3000.0 * std::exp2(i / 12.0), hi = 3000.0 * std::exp2((i + 1) / 12.0), s = bandSum(p, lo, hi);
      if (s > best) { best = s; bestHz = 3000.0 * std::exp2((i + 0.5) / 12.0); }
    }
    peaks.push_back(static_cast<float>(bestHz));
    kept.emplace_back(p, p + Stft::kBins);
  });
  Sib r;
  r.frames = static_cast<int>(peaks.size());
  if (peaks.empty()) return r;
  r.hz = pct(peaks, 50);
  double s = 0.0;
  for (const auto& p : kept) s += bandSum(p.data(), 0.75 * r.hz, sr / 2);
  r.levelDb = static_cast<float>(10.0 * std::log10(s / kept.size() + 1e-30));
  return r;
}

// 20 ms frame peaks of the < 150 Hz band (LR4 low-pass, as in DePlosive).
std::vector<float> lowBandPeaks(const std::vector<float>& x, double sr) {
  Biquad lp[2];
  for (auto& b : lp) { b.prepare(sr, 1); b.setLowpass(150.0, 0.7071); }
  std::vector<float> y(x);
  for (auto& v : y) v = lp[1].processSample(lp[0].processSample(v));
  return frames(y, sr).peakDb;
}

std::vector<float> confidentMidi(const std::vector<float>& x, double sr) {
  std::vector<float> m;
  for (const auto& f : PitchDetector::track(x.data(), x.size(), sr))
    if (f.hz > 0.0f && f.clarity >= 0.9f) m.push_back(static_cast<float>(hzToMidi(f.hz)));
  return m;
}

void setupEq(ParametricEq& e, const ChainParams::Eq& p) {  // mirrors VoiceChain's applyEq
  e.setHpf(p.hpfHz);
  e.setLowShelf({p.lowShelf.freq, p.lowShelf.gainDb, 0.707f, true});
  for (int i = 0; i < ParametricEq::kPeaks; ++i) e.setPeak(i, {p.bands[i].freq, p.bands[i].gainDb, p.bands[i].q, p.bands[i].on});
  e.setHighShelf({p.highShelf.freq, p.highShelf.gainDb, 0.707f, true});
}
double eqResponse(double sr, const ChainParams::Eq& p, double f, bool withHpf = true) {
  ParametricEq e;
  e.prepare(sr, 1);
  ChainParams::Eq q = p;
  if (!withHpf) q.hpfHz = 0.0f;
  setupEq(e, q);
  return e.responseDb(f);
}

struct VerifyOut { float lufs = kNone, peakDb = kNone, noiseDb = kNone; };
// Offline pass through the real chain: Silence then Reading, one continuous stream.
VerifyOut runChain(const ChainParams& p, const std::vector<float>& profile, const std::vector<float>& silence,
                   const std::vector<float>& reading, double sr) {
  constexpr int kBlock = 1024;
  VoiceChain c;
  c.prepare(sr, kBlock);
  c.setParams(p);
  if (!profile.empty()) c.denoiser().setProfile(profile);
  const size_t lat = static_cast<size_t>(c.latencySamples());
  std::vector<float> buf = concat(silence, reading);
  buf.resize(buf.size() + lat, 0.0f);
  for (size_t i = 0; i < buf.size(); i += kBlock) c.process(buf.data() + i, static_cast<int>(std::min<size_t>(kBlock, buf.size() - i)));
  VerifyOut o;
  const size_t s0 = lat + std::min(silence.size(), static_cast<size_t>(sr)), s1 = lat + silence.size();  // skip 1 s settling
  if (s1 > s0) {
    double ss = 0.0;
    for (size_t i = s0; i < s1; ++i) ss += double(buf[i]) * buf[i];
    o.noiseDb = toDb(std::sqrt(ss / static_cast<double>(s1 - s0)));
  }
  if (!reading.empty()) {
    LoudnessMeter lm;
    lm.prepare(sr, kBlock, true);  // dual mono: loudness as Discord/OBS see the stereo-duplicated output
    float* r = buf.data() + s1;
    for (size_t i = 0; i < reading.size(); i += kBlock) lm.process(r + i, static_cast<int>(std::min<size_t>(kBlock, reading.size() - i)));
    o.lufs = static_cast<float>(lm.integratedLufs());
    if (!std::isfinite(o.lufs)) o.lufs = kNone;
    float pk = 0.0f;
    for (size_t i = 0; i < reading.size(); ++i) pk = std::max(pk, std::fabs(r[i]));
    o.peakDb = toDb(pk);
  }
  return o;
}

// Total level correction split into comp makeup (>= 0) and output gain (<= 0, so the limiter ceiling holds).
void setLevel(ChainParams& p, float totalDb) {
  p.comp.makeupDb = std::clamp(totalDb, 0.0f, 24.0f);
  p.output.gainDb = std::clamp(totalDb, -24.0f, 0.0f);
}

std::string hzCs(float hz) {
  return hz >= 1000.0f ? formatCs(hz / 1000.0, 1) + " kHz" : formatCs(std::round(hz / 5.0f) * 5.0f, 0) + " Hz";
}

// Target curves, third-octave dB relative to 1 kHz, bands 50 Hz ... 16 kHz (see thirdOctaveCenters()).
// Natural: LTASS-like (Acta Acustica 2026, research 03 §4.3): broad maximum 250-500 Hz (+7 dB), falling through
//   1 kHz, roughly flat -3 dB from 2 to 6.3 kHz, steep fall above 10 kHz (~ -16 dB/oct). Below 100 Hz it rolls
//   off (the HPF owns that region anyway).
// Broadcast: Natural with ~2 dB less at 200-400 Hz (mud) and +2 dB presence at 2-4 kHz.
// PopVocal: Natural with ~3 dB less low-mid (200-500 Hz), +1.5 dB presence and +3 dB "air" at 8-12.5 kHz.
//                                              50   63   80  100  125  160  200  250  315  400  500  630  800  1k
constexpr std::array<float, kThirdOctaves> kNatural = {-6, -3, 0, 2, 4, 5, 6, 7, 7, 7, 6, 4, 2, 0,
    /* 1.25k 1.6k 2k  2.5k 3.15k 4k  5k  6.3k  8k  10k 12.5k 16k */
           -1, -2, -3, -3, -3, -3, -3, -3.5f, -5, -7, -12, -18};
constexpr std::array<float, kThirdOctaves> kBroadcastDelta = {0, 0, 0, 0, 0, -0.5f, -1.5f, -2, -2, -1.5f, -0.5f, 0, 0, 0,
                                                              0, 0.5f, 1.5f, 2, 2, 1.5f, 0.5f, 0, 0, 0, 0, 0};
constexpr std::array<float, kThirdOctaves> kPopDelta = {0, 0, 0, 0, -0.5f, -1, -2.5f, -3, -3, -3, -2, -1, 0, 0,
                                                        0, 0, 0.5f, 1.5f, 1.5f, 1, 0.5f, 1, 2.5f, 3, 3, 2};

}  // namespace

std::string formatCs(double v, int decimals) {
  char buf[64];
  std::snprintf(buf, sizeof buf, "%.*f", decimals, v);
  std::string s(buf);
  std::replace(s.begin(), s.end(), '.', ',');
  if (!s.empty() && s[0] == '-') {
    if (s.find_first_not_of("-0,") == std::string::npos) return s.substr(1);  // "-0,0" -> "0,0"
    s = "\xE2\x88\x92" + s.substr(1);  // U+2212 MINUS SIGN
  }
  return s;
}

float denoiseAmountForSnr(float snrDb) {
  const float t = std::clamp((snrDb - 20.0f) / 25.0f, 0.0f, 1.0f);
  return 1.0f - 0.7f * t;
}

const std::array<float, kThirdOctaves>& targetCurve(ProfileKind kind) {
  static const auto make = [](const std::array<float, kThirdOctaves>& d) {
    std::array<float, kThirdOctaves> r{};
    for (int i = 0; i < kThirdOctaves; ++i) r[i] = kNatural[i] + d[i];
    return r;
  };
  static const std::array<float, kThirdOctaves> broadcast = make(kBroadcastDelta), pop = make(kPopDelta);
  return kind == ProfileKind::Singing ? pop : broadcast;
}

void Calibrator::begin(double sampleRate, ProfileKind kind, const ChainParams& base) {
  sr_ = sampleRate > 0.0 ? sampleRate : 48000.0;
  kind_ = kind;
  base_ = base;
  clampParams(base_);
  for (auto& a : audio_) a.clear();
}

void Calibrator::addAudio(CalibStep step, const float* x, size_t n) {
  if (step == CalibStep::Count || x == nullptr) return;
  auto& a = audio_[idx(step)];
  for (size_t i = 0; i < n; ++i) a.push_back(std::isfinite(x[i]) ? x[i] : 0.0f);
}

float Calibrator::noiseFloorDb() const {
  if (!audio(CalibStep::Silence).empty()) return pct(frames(audio(CalibStep::Silence), sr_).rmsDb, 10);
  return pct(frames(concat(audio(CalibStep::Level), audio(CalibStep::Reading)), sr_).rmsDb, 10);  // pauses
}

StepReport Calibrator::finishStep(CalibStep step) {
  StepReport r;
  if (step == CalibStep::Count) return r;
  const auto& x = audio(step);
  const double secs = static_cast<double>(x.size()) / sr_;
  const float floorDb = noiseFloorDb();
  auto fail = [&](std::string msg) { r.ok = false; r.messageCs = std::move(msg); clearStep(step); return r; };
  if (secs < 1.0) return fail(L("Nahrávka je moc krátká. Zkus to prosím znovu.", "The recording is too short. Please try again."));
  const Frames f = frames(x, sr_);
  switch (step) {
    case CalibStep::Level: {
      float pk = 0.0f;
      for (float v : x) pk = std::max(pk, std::fabs(v));
      const float speechPk = pct(f.peakDb, 95);
      r.metrics = {{"peakDb", toDb(pk)}, {"speechPeakDb", speechPk}};
      if (toDb(pk) > -0.5f) return fail(L("Ztlum mikrofon nebo se kousek oddal, signál se přebudil (clipping).", "Turn the mic down or move back a little, the signal clipped."));
      if (speechPk < -30.0f) return fail(L("Přidej gain nebo se přibliž k mikrofonu, řeč je moc tichá.", "Add gain or move closer to the mic, your voice is too quiet."));
      r.messageCs = L("Úroveň je v pořádku, špičky řeči ", "Level is fine, speech peaks at ") + formatCs(speechPk, 0) + " dB.";
      break;
    }
    case CalibStep::Silence: {
      // Room noise wobbles and short bangs happen, so judge the sustained level (75th percentile), not the peaks.
      const float fl = pct(f.rmsDb, 10), p75 = pct(f.rmsDb, 75), spread = p75 - fl;
      r.metrics = {{"noiseFloorDb", fl}, {"spreadDb", spread}};
      // A very quiet mic wobbles by many dB around the digital floor (e.g. -85 to -65), that is not noise: only judge it above -55 dB.
      if (spread > 15.0f && p75 > -55.0f) return fail(L("V tichu jsem pořád slyšel hlas nebo hluk. Zkus to znovu a chvíli mlč, běžný šum místnosti nevadí.", "I kept hearing a voice or noise in the silence. Try again and stay quiet for a moment, normal room noise is fine."));
      r.messageCs = L("Šum v místnosti ", "Room noise ") + formatCs(fl, 0) + " dB.";
      break;
    }
    case CalibStep::Reading: {
      // Count activity, not just continuous speech: frames within 140 ms of a loud frame count too,
      // so gaps between beatbox hits or between words don't eat the total.
      const float thr = floorDb + kActiveAboveFloorDb;
      const int n = static_cast<int>(f.rmsDb.size()), pad = 7;
      std::vector<char> on(static_cast<size_t>(n), 0);
      for (int i = 0; i < n; ++i)
        if (f.rmsDb[static_cast<size_t>(i)] > thr)
          for (int j = std::max(0, i - pad); j <= std::min(n - 1, i + pad); ++j) on[static_cast<size_t>(j)] = 1;
      const float active = static_cast<float>(std::count(on.begin(), on.end(), 1)) * 0.02f;
      r.metrics = {{"activeSpeechS", active}};
      if (active < 5.0f)
        return fail(L("Zachytil jsem jen ", "I only caught ") + formatCs(active, 1) + L(" s aktivity, potřebuju aspoň 5 s. Zkus to ještě jednou a jdi do toho naplno.", " s of activity, I need at least 5 s. Try once more and go all out."));
      r.messageCs = L("Mám to, ", "Got it, ") + formatCs(active, 0) + L(" s aktivity.", " s of activity.");
      break;
    }
    case CalibStep::Sibilance: {
      const Sib s = analyzeSibilance(x, sr_, floorDb);
      r.metrics = {{"sibilanceHz", s.hz}, {"frames", static_cast<float>(s.frames)}};
      if (s.frames < 3) return fail(L("Sykavky jsem skoro neslyšel. Přečti větu znovu a výrazně vyslov s, š, c, č.", "I barely heard any sibilants. Read the line again and stress the s and sh sounds."));
      r.messageCs = L("Sykavky máš kolem ", "Your sibilance sits around ") + hzCs(s.hz) + ".";
      break;
    }
    case CalibStep::Plosives: {
      const float pop = pct(lowBandPeaks(x, sr_), 95);
      r.metrics = {{"plosivePeakDb", pop}};
      r.messageCs = L("Výbuchy hlásek mám změřené.", "Plosives measured.");
      break;
    }
    case CalibStep::Range: {
      const auto m = confidentMidi(x, sr_);
      const float lo = pct(m, 5), hi = pct(m, 95), span = m.size() < 10 ? 0.0f : hi - lo;
      r.metrics = {{"lowMidi", lo}, {"highMidi", hi}, {"semitones", span}};
      if (span < 5.0f)
        return fail(L("Zachytil jsem rozsah jen ", "I only caught a range of ") + formatCs(span, 0) + L(" půltónů. Zazpívej plynule od nejnižšího po nejvyšší tón.", " semitones. Sing smoothly from your lowest to your highest note."));
      r.messageCs = L("Rozsah ", "Range ") + noteName(static_cast<int>(std::lround(lo))) + L(" až ", " to ") + noteName(static_cast<int>(std::lround(hi))) + ".";
      break;
    }
    case CalibStep::Count: break;
  }
  r.ok = true;
  return r;
}

CalibrationResult Calibrator::compute() {
  CalibrationResult res;
  Measurements& m = res.m;
  ChainParams p = base_;
  const auto& level = audio(CalibStep::Level);
  const auto& silence = audio(CalibStep::Silence);
  const auto& reading = audio(CalibStep::Reading);
  const float shape = p.macro.shape, intensity = p.macro.intensity;
  const float floorDb = noiseFloorDb();
  const bool haveFloor = floorDb > kNone + 1.0f;
  auto active = [&](float rmsDb) { return rmsDb > floorDb + kActiveAboveFloorDb; };

  // --- input gain: speech peaks (95th pct of 20 ms frame peaks) to -12 dBFS
  const std::vector<float> speech = concat(level, reading);
  const Frames sf = frames(speech, sr_);
  if (!sf.peakDb.empty()) {
    m.speechPeakDb = pct(sf.peakDb, 95);
    p.input.gainDb = std::clamp(kPeakTargetDb - m.speechPeakDb, -24.0f, 24.0f);
    std::vector<float> act;
    for (float v : sf.rmsDb) if (active(v)) act.push_back(v);
    m.speechRmsDb = pct(act, 50);
  }
  const float gain = p.input.gainDb;

  // --- gate + denoise from the noise floor (gate sits after input gain: threshold in that scale)
  if (haveFloor) {
    m.noiseFloorDb = floorDb;
    p.gate.on = true;
    p.gate.thresholdDb = floorDb + gain + 8.0f;
    // Never let the gate sit within 15 dB of the median speech level: soft syllables must pass on noisy mics.
    if (m.speechRmsDb > kNone) p.gate.thresholdDb = std::min(p.gate.thresholdDb, m.speechRmsDb + gain - 15.0f);
    p.gate.thresholdDb = std::clamp(p.gate.thresholdDb, -80.0f, -30.0f);
    p.gate.rangeDb = 25.0f;
    if (m.speechRmsDb > kNone) {
      m.snrDb = m.speechRmsDb - floorDb;
      p.denoise.on = true;
      p.denoise.amount = denoiseAmountForSnr(m.snrDb);
    }
  }

  // --- Range (Singing): 5th / 95th pct of confident f0
  if (!audio(CalibStep::Range).empty()) {
    const auto mid = confidentMidi(audio(CalibStep::Range), sr_);
    if (mid.size() >= 10) { m.lowMidi = pct(mid, 5); m.highMidi = pct(mid, 95); }
  }

  // --- EQ from the long-term spectrum of active Reading frames vs the target curve
  float mudCutDb = 0.0f, mudHz = 0.0f;
  bool haveEq = false;
  if (!reading.empty()) {
    const Frames rf = frames(reading, sr_);
    m.activeSpeechS = static_cast<float>(std::count_if(rf.rmsDb.begin(), rf.rmsDb.end(), active)) * 0.02f;
    ThirdOctaveAnalyzer an(sr_);
    an.add(reading.data(), reading.size(), active);
    if (an.frames() > 0) {
      const auto& fc = thirdOctaveCenters();
      const auto& target = targetCurve(kind_);
      m.ltasDb = an.bandsDb();
      const float ltasMax = *std::max_element(m.ltasDb.begin(), m.ltasDb.end());
      // HPF: lowest band within 25 dB of the strongest band ("lowest stable energy"), x 0.8.
      int lowest = 0;
      while (lowest < kThirdOctaves - 1 && m.ltasDb[lowest] < ltasMax - 25.0f) ++lowest;
      float hpf = std::clamp(0.8f * fc[lowest], 90.0f, 120.0f);
      if (kind_ == ProfileKind::Singing)
        hpf = m.lowMidi > 0.0f ? std::clamp(0.7f * static_cast<float>(midiToHz(m.lowMidi)), 50.0f, 120.0f)
                               : std::clamp(0.8f * fc[lowest], 50.0f, 120.0f);
      // Room noise per band: bands where speech is < 10 dB above it are left out of the fit (no boosting of hiss).
      std::array<float, kThirdOctaves> noiseB;
      noiseB.fill(-200.0f);
      if (!silence.empty()) { ThirdOctaveAnalyzer na(sr_); na.add(silence.data(), silence.size()); noiseB = na.bandsDb(); }
      auto noisy = [&](int b) { return m.ltasDb[b] - noiseB[b] < 10.0f; };
      // Smoothing across bands in the power domain over a 1-octave window (weights 1/2, 1, 1/2): fills the third-octave
      // gaps between low voice harmonics instead of "correcting" them.
      std::array<float, kThirdOctaves> rel{}, desired{};
      std::array<bool, kThirdOctaves> valid{};
      std::vector<float> mids;
      for (int b = 0; b < kThirdOctaves; ++b) {
        double s = 0.0, w = 0.0;
        for (int nb = std::max(0, b - 1); nb <= std::min(kThirdOctaves - 1, b + 1); ++nb)
          if (m.ltasDb[nb] > -150.0f) { const double wt = nb == b ? 1.0 : 0.5; s += wt * std::pow(10.0, m.ltasDb[nb] / 10.0); w += wt; }
        valid[b] = fc[b] >= 1.25f * hpf && fc[b] <= 12500.0f && m.ltasDb[b] > -150.0f;  // above HPF, no air boosts
        rel[b] = valid[b] ? static_cast<float>(10.0 * std::log10(s / w)) - target[b] : 0.0f;
        if (valid[b] && !noisy(b) && fc[b] >= 500.0f && fc[b] <= 4000.0f) mids.push_back(rel[b]);
      }
      // Level-independent (shape only); the median keeps one boomy or harsh region from shifting the reference.
      const float offset = mids.empty() ? 0.0f : pct(mids, 50);
      for (int b = 0; b < kThirdOctaves; ++b) {
        if (!valid[b]) continue;
        rel[b] -= offset;  // excess over the target curve
        desired[b] = shape * std::clamp(-rel[b], -kMaxBandDb, kMaxBandDb);
        if (noisy(b)) desired[b] = 0.0f;
      }
      for (int b = 0; b < kThirdOctaves; ++b)
        if (valid[b] && fc[b] >= 200.0f && fc[b] <= 400.0f && rel[b] > m.mudExcessDb) { m.mudExcessDb = rel[b]; mudHz = fc[b]; }
      m.eqTargetDb = desired;

      ChainParams::Eq eq = p.eq;
      eq.on = true;
      eq.hpfHz = hpf;
      auto meanDesired = [&](float lo, float hi) {
        double s = 0.0; int n = 0;
        for (int b = 0; b < kThirdOctaves; ++b) if (valid[b] && fc[b] >= lo && fc[b] <= hi) { s += desired[b]; ++n; }
        return n > 0 ? static_cast<float>(s / n) : 0.0f;
      };
      eq.lowShelf = {kLowShelfHz, std::clamp(meanDesired(0, 160), -kMaxBandDb, kMaxBandDb)};
      eq.highShelf = {kHighShelfHz, std::clamp(meanDesired(8000, 12500), -kMaxBandDb, kMaxBandDb)};
      for (auto& bd : eq.bands) bd = {false, 1000.0f, 0.0f, kPeakQ};
      auto residual = [&](int b) { return desired[b] - static_cast<float>(eqResponse(sr_, eq, fc[b], false)); };
      int used = 0;
      if (m.mudExcessDb > 3.0f) {  // mud cut first, so it always gets a band
        int b = 0; while (fc[b] != mudHz) ++b;
        const float g = std::clamp(residual(b), -kMaxBandDb, 0.0f);
        if (g < -0.5f) { eq.bands[used++] = {true, mudHz, g, kPeakQ}; mudCutDb = g; }
      }
      for (int it = 0; it < 16; ++it) {  // greedy: largest residual gets a peak (or tops up an existing one)
        int best = -1; float br = 0.0f;
        for (int b = 0; b < kThirdOctaves; ++b)
          if (valid[b] && !noisy(b) && std::fabs(residual(b)) > std::fabs(br)) { br = residual(b); best = b; }
        if (best < 0 || std::fabs(br) < 0.5f) break;
        int slot = -1;
        for (int i = 0; i < used; ++i) if (eq.bands[i].freq == fc[best]) slot = i;
        if (slot < 0) {
          if (used == ParametricEq::kPeaks) break;
          slot = used++;
          eq.bands[slot] = {true, fc[best], 0.0f, kPeakQ};
        }
        const float before = eq.bands[slot].gainDb;
        eq.bands[slot].gainDb = std::clamp(before + br, -kMaxBandDb, kMaxBandDb);
        if (eq.bands[slot].gainDb == before) break;  // saturated: no progress possible
      }
      for (int it = 0; it < 4; ++it) {  // total boost cap: scale all boosts down until the response <= +8 dB
        double mx = -100.0;
        for (double f = 40.0; f < 16000.0; f *= 1.03) mx = std::max(mx, eqResponse(sr_, eq, f, false));
        if (mx <= kMaxBoostDb) break;
        const float k = static_cast<float>(kMaxBoostDb / mx) * 0.98f;
        for (auto& bd : eq.bands) if (bd.gainDb > 0.0f) bd.gainDb *= k;
        if (eq.lowShelf.gainDb > 0.0f) eq.lowShelf.gainDb *= k;
        if (eq.highShelf.gainDb > 0.0f) eq.highShelf.gainDb *= k;
      }
      if (mudCutDb < 0.0f) mudCutDb = eq.bands[0].gainDb;  // after top-ups (cuts are never scaled by the cap)
      p.eq = eq;
      haveEq = true;
    }
  }

  // --- de-esser: centre = median sibilant peak; threshold = sibilant band level at the de-esser input - 6 dB x intensity
  if (!audio(CalibStep::Sibilance).empty()) {
    const Sib s = analyzeSibilance(audio(CalibStep::Sibilance), sr_, floorDb);
    if (s.frames >= 3) {
      m.sibilanceHz = s.hz; m.sibilanceLevelDb = s.levelDb;
      p.deesser.on = true;
      p.deesser.freqHz = std::clamp(s.hz, 3000.0f, 10000.0f);
      p.deesser.thresholdDb = s.levelDb + gain + static_cast<float>(eqResponse(sr_, p.eq, s.hz)) - 6.0f * intensity;
    }
  }

  // --- de-plosive: between the voiced low-band level and the pops (at least 6 dB above voiced); before the EQ
  if (!audio(CalibStep::Plosives).empty()) {
    m.plosivePeakDb = pct(lowBandPeaks(audio(CalibStep::Plosives), sr_), 95);
    const std::vector<float> lowPk = lowBandPeaks(speech, sr_);
    std::vector<float> voiced;
    for (size_t i = 0; i < lowPk.size() && i < sf.rmsDb.size(); ++i) if (active(sf.rmsDb[i])) voiced.push_back(lowPk[i]);
    m.voicedLowDb = pct(voiced, 50);
    if (m.voicedLowDb > kNone) {
      p.deplosive.on = true;
      p.deplosive.thresholdDb = std::max(m.voicedLowDb + 6.0f, 0.5f * (m.voicedLowDb + m.plosivePeakDb)) + gain;
    }
  }

  // --- compressor from the short-term level distribution of Reading (400 ms RMS, after input gain)
  if (!reading.empty()) {
    const Frames st = frames(reading, sr_, 0.4, 0.1);
    std::vector<float> lv;
    for (float v : st.rmsDb) if (active(v)) lv.push_back(v + gain);
    if (!lv.empty()) {
      m.shortTermMedianDb = pct(lv, 50);
      m.loudnessRangeDb = pct(lv, 90) - pct(lv, 10);
      const float r0 = 2.0f + 2.0f * std::clamp((m.loudnessRangeDb - 6.0f) / 12.0f, 0.0f, 1.0f);  // 2..4:1
      p.comp.on = true;
      p.comp.thresholdDb = m.shortTermMedianDb + 3.0f;  // detector reads a sine as its peak (RMS + 3 dB)
      p.comp.ratio = std::clamp(1.0f + (r0 - 1.0f) * 2.0f * intensity, 1.0f, 8.0f);  // intensity 0.5 = as measured
      p.comp.attackMs = 10.0f;
      p.comp.releaseMs = 120.0f;
    }
  }

  p.limiter.on = true;
  p.limiter.ceilingDb = -1.0f;
  p.output.targetLufs = kind_ == ProfileKind::Singing ? -18.0f : -16.0f;
  clampParams(p);

  // --- learned noise profile, in the scale the denoiser sees (after input gain)
  if (silence.size() >= static_cast<size_t>(SpectralNoiseReducer::kFft)) {
    std::vector<float> g(silence);
    const float lin = std::pow(10.0f, gain / 20.0f);
    for (auto& v : g) v *= lin;
    SpectralNoiseReducer nr;
    nr.prepare(sr_, 512);
    res.noiseProfile = nr.measureProfile(g.data(), g.size());
  }

  // --- level to the loudness target: probe with no makeup, set it, Verify, one bounded correction.
  // shortcut: runs the chain at the calibration rate; RNNoise only runs at 48 kHz (the engine requests 48 kHz).
  if (!reading.empty()) {
    const float target = p.output.targetLufs;
    setLevel(p, 0.0f);
    const VerifyOut probe = runChain(p, res.noiseProfile, silence, reading, sr_);
    if (probe.lufs > kNone) {
      float total = target - probe.lufs;
      setLevel(p, total);
      VerifyOut v = runChain(p, res.noiseProfile, silence, reading, sr_);
      if (v.lufs > kNone && std::fabs(v.lufs - target) > 1.5f) {
        total += std::clamp(target - v.lufs, -6.0f, 6.0f);
        setLevel(p, total);
        v = runChain(p, res.noiseProfile, silence, reading, sr_);
      }
      m.verifiedLufs = v.lufs; m.verifiedPeakDb = v.peakDb; m.residualNoiseDb = v.noiseDb;
    }
  }
  clampParams(p);
  res.params = p;

  // --- explanation (Czech, real numbers)
  auto& ex = res.explanationCs;
  if (m.speechPeakDb > kNone) {
    const float g = p.input.gainDb;
    ex.push_back(std::fabs(g) < 0.5f ? L("Vstup je akorát, špičky řeči máš kolem ", "Input is just right, speech peaks around ") + formatCs(m.speechPeakDb, 0) + " dB."
                 : std::string(g > 0 ? L("Vstup jsem zesílil", "I raised the input") : L("Vstup jsem zeslabil", "I lowered the input")) + L(" o ", " by ") + formatCs(std::fabs(g), 0) +
                       L(" dB, aby špičky řeči byly kolem ", " dB so speech peaks sit around ") + formatCs(kPeakTargetDb, 0) + " dB.");
  }
  if (haveFloor)
    ex.push_back(L("Šum v místnosti ", "Room noise ") + formatCs(m.noiseFloorDb + gain, 0) + " dB" + (std::fabs(gain) >= 0.5f ? L(" (po úpravě vstupu)", " (after input gain)") : "") +
                 L(". Gate jsem nastavil na ", ". Gate set to ") + formatCs(p.gate.thresholdDb, 0) + L(" dB a odšumění na ", " dB and noise removal to ") +
                 formatCs(std::round(p.denoise.amount * 100.0f), 0) + " %.");
  if (haveEq) {
    std::string s = L("High-pass na ", "High-pass at ") + hzCs(p.eq.hpfHz) + L(" ořízne hučení.", " removes rumble.");
    const EqBandParams* big = nullptr;
    for (const auto& bd : p.eq.bands) if (bd.on && (!big || std::fabs(bd.gainDb) > std::fabs(big->gainDb))) big = &bd;
    if (mudCutDb < -0.5f)
      s += L(" Kolem ", " Around ") + hzCs(mudHz) + L(" máš navíc ", " you have an extra ") + formatCs(m.mudExcessDb, 0) + L(" dB, ubral jsem ", " dB, I cut ") + formatCs(-mudCutDb, 0) + " dB.";
    else if (big && std::fabs(big->gainDb) >= 1.0f)
      s += L(" Kolem ", " Around ") + hzCs(big->freq) + (big->gainDb > 0 ? L(" jsem přidal ", " I boosted ") : L(" jsem ubral ", " I cut ")) + formatCs(std::fabs(big->gainDb), 0) + " dB.";
    ex.push_back(s);
  }
  if (m.sibilanceHz > 0.0f) ex.push_back(L("Sykavky máš kolem ", "Your sibilance sits around ") + hzCs(m.sibilanceHz) + L(", tam pracuje de-esser.", ", the de-esser works there."));
  if (m.shortTermMedianDb > kNone)
    ex.push_back(L("Kompresor srovnává hlasitost od ", "Compressor evens out the level from ") + formatCs(p.comp.thresholdDb, 0) + L(" dB v poměru ", " dB at a ratio of ") + formatCs(p.comp.ratio, 1) + " : 1.");
  if (m.lowMidi > 0.0f)
    ex.push_back(L("Tvůj rozsah je ", "Your range is ") + noteName(static_cast<int>(std::lround(m.lowMidi))) + L(" až ", " to ") +
                 noteName(static_cast<int>(std::lround(m.highMidi))) + ".");
  ex.push_back(m.verifiedLufs > kNone
                   ? L("Výsledná hlasitost ", "Final loudness ") + formatCs(m.verifiedLufs, 0) + L(" LUFS, špička ", " LUFS, peak ") + formatCs(m.verifiedPeakDb, 0) + " dB."
                   : L("Cíl hlasitosti ", "Loudness target ") + formatCs(p.output.targetLufs, 0) + L(" LUFS, limiter drží špičky na ", " LUFS, the limiter holds peaks at ") + formatCs(p.limiter.ceilingDb, 0) + " dB.");
  return res;
}

}  // namespace hlas
