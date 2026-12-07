#include "hlas/coach.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "hlas/analysis/music.h"
#include "hlas/json.h"

namespace hlas::coach {
namespace {
constexpr double kDefaultHop = 256.0 / 48000.0;
constexpr double kPi = 3.14159265358979323846;
inline bool voiced(const PitchFrame& p) { return p.hz > 0.0f; }

double percentile(std::vector<double> v, double q) {  // linear interpolation, v non-empty
  std::sort(v.begin(), v.end());
  const double pos = q * static_cast<double>(v.size() - 1);
  const size_t i = static_cast<size_t>(pos);
  const double fr = pos - static_cast<double>(i);
  return i + 1 < v.size() ? v[i] * (1 - fr) + v[i + 1] * fr : v[i];
}
double meanOf(const std::vector<double>& v) { double s = 0; for (double x : v) s += x; return v.empty() ? 0 : s / static_cast<double>(v.size()); }
double sdOf(const std::vector<double>& v, double m) {
  double s = 0; for (double x : v) s += (x - m) * (x - m);
  return v.empty() ? 0 : std::sqrt(s / static_cast<double>(v.size()));
}
double centsTo(float hz, double midi) { return 100.0 * (hzToMidi(hz) - midi); }

struct Run { size_t first = 0, last = 0; double durS = 0; bool any = false; };
// Longest run of voiced frames (longestBreak = largest gap of any size); unvoiced time between two voiced frames (t_next - t_prev - hop) < bridgeS is bridged.
Run longestRun(const std::vector<PitchFrame>& f, double bridgeS, double* longestBreak = nullptr, double* voicedS = nullptr) {
  const double hop = estimateHopS(f);
  Run best, cur;
  double prevT = 0, brk = 0, vs = 0;
  for (size_t i = 0; i < f.size(); ++i) {
    if (!voiced(f[i])) continue;
    vs += hop;
    const double t = f[i].timeS;
    if (cur.any) {
      const double gap = t - prevT - hop;
      brk = std::max(brk, gap);
      if (gap < bridgeS - 1e-9) cur.last = i;
      else cur = Run{i, i, 0, true};
    } else cur = Run{i, i, 0, true};
    cur.durS = f[cur.last].timeS - f[cur.first].timeS + hop;
    if (cur.durS > best.durS) best = cur;
    prevT = t;
  }
  if (longestBreak) *longestBreak = brk;
  if (voicedS) *voicedS = vs;
  return best;
}
}  // namespace

double estimateHopS(const std::vector<PitchFrame>& f) {
  if (f.size() < 2) return kDefaultHop;
  std::vector<double> d;
  const size_t n = std::min<size_t>(f.size() - 1, 2000);
  for (size_t i = 0; i < n; ++i) if (f[i + 1].timeS > f[i].timeS) d.push_back(f[i + 1].timeS - f[i].timeS);
  return d.empty() ? kDefaultHop : percentile(d, 0.5);
}

WarmupResult scoreWarmup(const std::vector<PitchFrame>& f) {
  WarmupResult r;
  longestRun(f, 0.300, &r.longestBreakS, &r.voicedS);
  r.pass = r.voicedS >= 60.0 && r.longestBreakS < 0.300;
  return r;
}

RangeResult scoreRange(const std::vector<PitchFrame>& f) {
  RangeResult r;
  const double hop = estimateHopS(f);
  std::vector<double> m;
  const PitchFrame* prev = nullptr;
  for (const auto& p : f) {
    if (!voiced(p) || p.clarity < 0.9f) continue;
    const double mi = hzToMidi(p.hz);
    if (prev && p.timeS - prev->timeS <= 2.5 * hop) {
      const double d = std::fabs(mi - hzToMidi(prev->hz));
      if (d >= 10.5 && d <= 13.5) ++r.cracks;
    }
    m.push_back(mi);
    prev = &p;
  }
  if (m.size() < 20) return r;
  r.lowMidi = percentile(m, 0.05); r.highMidi = percentile(m, 0.95);
  r.lowHz = midiToHz(r.lowMidi); r.highHz = midiToHz(r.highMidi);
  r.lowNote = noteName(static_cast<int>(std::lround(r.lowMidi))); r.highNote = noteName(static_cast<int>(std::lround(r.highMidi)));
  r.ok = true;
  return r;
}

PitchMatchResult scorePitchMatch(const std::vector<PitchFrame>& f, double targetMidi) {
  PitchMatchResult r;
  double t0 = -1;
  std::vector<double> c;
  for (const auto& p : f) {
    if (!voiced(p)) continue;
    if (t0 < 0) t0 = p.timeS;
    if (p.timeS - t0 >= 0.150) c.push_back(centsTo(p.hz, targetMidi));
  }
  if (c.size() < 5) return r;
  r.meanCents = meanOf(c); r.sdCents = sdOf(c, r.meanCents);
  const double a = std::fabs(r.meanCents);
  r.tier = a <= 20 ? Tier::Great : a <= 35 ? Tier::Good : a <= 50 ? Tier::Ok : Tier::Miss;
  r.score = std::clamp(100.0 - 1.6 * a - 0.6 * r.sdCents, 0.0, 100.0);
  r.ok = true;
  return r;
}

SustainResult scoreSustain(const std::vector<PitchFrame>& f) {
  SustainResult r;
  const Run run = longestRun(f, 0.150);
  if (!run.any) return r;
  std::vector<double> t, c;
  for (size_t i = run.first; i <= run.last; ++i) if (voiced(f[i])) { t.push_back(f[i].timeS - f[run.first].timeS); c.push_back(1200.0 * std::log2(f[i].hz / 440.0)); }
  if (c.size() < 10) return r;
  r.durationS = run.durS;
  const double mc = meanOf(c);
  r.sdCents = sdOf(c, mc);
  // Least-squares line c = a + b t.
  const double mt = meanOf(t);
  double sxx = 0, sxy = 0;
  for (size_t i = 0; i < c.size(); ++i) { sxx += (t[i] - mt) * (t[i] - mt); sxy += (t[i] - mt) * (c[i] - mc); }
  const double slope = sxx > 0 ? sxy / sxx : 0;
  r.driftCentsPerS = slope;
  r.ok = true;
  if (t.back() < 1.0) return r;  // too short to see a 3-9 Hz modulation
  // Hann-windowed DFT of the detrended contour at 3..9 Hz (works on the non-uniform voiced timestamps).
  const double T = t.back() > 0 ? t.back() : 1.0;
  double bestA = 0, bestF = 0;
  for (double fr = 3.0; fr <= 9.0 + 1e-9; fr += 0.05) {
    double re = 0, im = 0, ws = 0;
    for (size_t i = 0; i < c.size(); ++i) {
      const double w = 0.5 - 0.5 * std::cos(2 * kPi * t[i] / T);
      const double x = (c[i] - (mc + slope * (t[i] - mt))) * w;
      re += x * std::cos(2 * kPi * fr * t[i]); im -= x * std::sin(2 * kPi * fr * t[i]); ws += w;
    }
    const double a = 2.0 * std::hypot(re, im) / ws;
    if (a > bestA) { bestA = a; bestF = fr; }
  }
  r.vibratoRateHz = bestF; r.vibratoExtentCents = 2.0 * bestA;
  r.hasVibrato = r.vibratoExtentCents >= 20.0;
  return r;
}

double maxPhonationTimeS(const std::vector<PitchFrame>& f, double bridgeS) { return longestRun(f, bridgeS).durS; }

SpeakingStats speakingStats(const std::vector<PitchFrame>& f) {
  SpeakingStats r;
  std::vector<double> hz, st;
  for (const auto& p : f) if (voiced(p)) { hz.push_back(p.hz); st.push_back(hzToMidi(p.hz)); }
  if (st.size() < 20) return r;
  r.medianHz = percentile(hz, 0.5);
  r.sdSemitones = sdOf(st, meanOf(st));
  r.rangeSemitones = percentile(st, 0.95) - percentile(st, 0.05);
  r.ok = true;
  return r;
}

Expressiveness expressiveness(const SpeakingStats& now, const SpeakingStats& base) {
  Expressiveness e;
  if (!now.ok || !base.ok || base.sdSemitones <= 0 || base.rangeSemitones <= 0) return e;
  e.sdRatio = now.sdSemitones / base.sdSemitones; e.rangeRatio = now.rangeSemitones / base.rangeSemitones;
  e.ok = true;
  return e;
}

TakeScore scoreTake(const std::vector<PitchFrame>& f, const std::vector<MelodyNote>& melody) {
  TakeScore ts;
  int tot = 0, within = 0;
  for (const auto& n : melody) {
    NoteScore ns;
    const double skip = std::min(0.150, 0.25 * (n.endS - n.startS));
    double sum = 0; int w = 0;
    for (const auto& p : f) {
      if (!voiced(p) || p.timeS < n.startS + skip || p.timeS >= n.endS) continue;
      const double c = centsTo(p.hz, n.midi);
      sum += c; ++ns.voicedFrames; if (std::fabs(c) <= 50.0) ++w;
    }
    if (ns.voicedFrames) { ns.meanCents = sum / ns.voicedFrames; ns.pctWithin50 = 100.0 * w / ns.voicedFrames; }
    tot += ns.voicedFrames; within += w;
    ts.notes.push_back(ns);
  }
  ts.pctWithin50 = tot ? 100.0 * within / tot : 0;
  return ts;
}

TakeComparison takeCompare(const std::vector<PitchFrame>& a, const std::vector<PitchFrame>& b, const std::vector<MelodyNote>& m) {
  return {scoreTake(a, m), scoreTake(b, m)};
}

// ---------------------------------------------------------------- history
int updatePersonalBests(PersonalBests& b, const SessionRecord& s) {
  int fl = 0;
  if (s.exercise == "S3" && s.score > b.bestPitchScore) { b.bestPitchScore = s.score; fl |= kBestPitch; }
  if (s.exercise == "S6" && s.sdCents > 0 && (b.bestSustainSd <= 0 || s.sdCents < b.bestSustainSd)) { b.bestSustainSd = s.sdCents; fl |= kBestSustain; }
  if (s.exercise == "S7" && s.mptS > b.bestMptS) { b.bestMptS = s.mptS; fl |= kBestMpt; }
  if (s.exercise == "S2" && s.highMidi > s.lowMidi && s.highMidi - s.lowMidi > b.highMidi - b.lowMidi) {
    b.lowMidi = s.lowMidi; b.highMidi = s.highMidi; fl |= kBestRange;
  }
  return fl;
}

namespace {
// Seconds since 1970 from "YYYY-MM-DDThh:mm:ss..." (civil-days algorithm); -1 on a malformed string.
double isoSeconds(const std::string& s) {
  int y, mo, d, h = 0, mi = 0, se = 0;
  if (std::sscanf(s.c_str(), "%d-%d-%dT%d:%d:%d", &y, &mo, &d, &h, &mi, &se) < 3 || mo < 1 || mo > 12 || d < 1 || d > 31) return -1;
  y -= mo <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400, yoe = y - era * 400;
  const int doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return (era * 146097.0 + doe - 719468.0) * 86400.0 + h * 3600.0 + mi * 60.0 + se;
}
}  // namespace

int countWeekSessions(const std::vector<SessionRecord>& h, const std::string& nowIso) {
  const double now = isoSeconds(nowIso);
  if (now < 0) return 0;
  int n = 0;
  for (const auto& s : h) { const double t = isoSeconds(s.dateIso); if (t >= 0 && now - t >= 0 && now - t < 7 * 86400.0) ++n; }
  return n;
}

// ---------------------------------------------------------------- JSON
namespace {
void num(Json& o, const char* k, double v) { o.set(k, Json::Num).num = v; }
double getNum(Json& o, const char* k, double def) { Json* n = o.find(k); return n && n->type == Json::Num ? n->num : def; }
}  // namespace

std::string sessionsToJson(const std::vector<SessionRecord>& v) {
  Json root; root.type = Json::Obj;
  num(root, "version", 1);
  Json& a = root.set("sessions", Json::Arr);
  for (const auto& s : v) {
    a.arr.emplace_back(); Json& o = a.arr.back(); o.type = Json::Obj;
    o.set("exercise", Json::Str).str = s.exercise; o.set("dateIso", Json::Str).str = s.dateIso;
    num(o, "durationS", s.durationS); num(o, "score", s.score); num(o, "targetMidi", s.targetMidi);
    num(o, "meanCents", s.meanCents); num(o, "sdCents", s.sdCents); num(o, "driftCentsPerS", s.driftCentsPerS);
    num(o, "mptS", s.mptS); num(o, "lowMidi", s.lowMidi); num(o, "highMidi", s.highMidi); num(o, "medianHz", s.medianHz);
    num(o, "cracks", s.cracks);
  }
  std::string out; writeJson(out, root); out += '\n';
  return out;
}

bool sessionsFromJson(const std::string& text, std::vector<SessionRecord>& out) {
  Json root;
  if (!parseJson(text, root) || root.type != Json::Obj) return false;
  Json* a = root.find("sessions");
  if (!a || a->type != Json::Arr) return false;
  std::vector<SessionRecord> v;
  for (auto& o : a->arr) {
    if (o.type != Json::Obj) return false;
    SessionRecord s;
    if (Json* n = o.find("exercise"); n && n->type == Json::Str) s.exercise = n->str;
    if (Json* n = o.find("dateIso"); n && n->type == Json::Str) s.dateIso = n->str;
    s.durationS = getNum(o, "durationS", 0); s.score = getNum(o, "score", 0); s.targetMidi = getNum(o, "targetMidi", 0);
    s.meanCents = getNum(o, "meanCents", 0); s.sdCents = getNum(o, "sdCents", 0); s.driftCentsPerS = getNum(o, "driftCentsPerS", 0);
    s.mptS = getNum(o, "mptS", 0); s.lowMidi = getNum(o, "lowMidi", 0); s.highMidi = getNum(o, "highMidi", 0);
    s.medianHz = getNum(o, "medianHz", 0); s.cracks = static_cast<int>(std::clamp(getNum(o, "cracks", 0), 0.0, 1e6));
    v.push_back(std::move(s));
  }
  out = std::move(v);
  return true;
}

std::string bestsToJson(const PersonalBests& b) {
  Json root; root.type = Json::Obj;
  num(root, "version", 1); num(root, "bestPitchScore", b.bestPitchScore); num(root, "bestSustainSd", b.bestSustainSd);
  num(root, "bestMptS", b.bestMptS); num(root, "lowMidi", b.lowMidi); num(root, "highMidi", b.highMidi);
  num(root, "weekSessions", b.weekSessions);
  std::string out; writeJson(out, root); out += '\n';
  return out;
}

bool bestsFromJson(const std::string& text, PersonalBests& out) {
  Json root;
  if (!parseJson(text, root) || root.type != Json::Obj) return false;
  PersonalBests b;
  b.bestPitchScore = getNum(root, "bestPitchScore", 0); b.bestSustainSd = getNum(root, "bestSustainSd", 0);
  b.bestMptS = getNum(root, "bestMptS", 0); b.lowMidi = getNum(root, "lowMidi", 0); b.highMidi = getNum(root, "highMidi", 0);
  b.weekSessions = static_cast<int>(std::clamp(getNum(root, "weekSessions", 0), 0.0, 1e6));
  out = b;
  return true;
}

}  // namespace hlas::coach
