// Voice Coach core: pure scoring functions over pitch tracks (PitchFrame) plus session/personal-best records.
// Exercise ids follow docs/research/04-voice-coach.md §5 (S1 warmup, S2 range, S3 pitch match, S6 sustain, S7 MPT,
// T1 speaking pitch, T5 expressiveness). Everything is deterministic and allocation-friendly (UI thread, not real-time).
#pragma once
#include <string>
#include <vector>

#include "hlas/analysis/pitch_detector.h"

namespace hlas::coach {

// A frame counts as voiced when hz > 0. Frame hop is estimated as the median time step (default 256/48000 s).
double estimateHopS(const std::vector<PitchFrame>& f);

// --- S1 warm-up gate: >= 60 s voiced and no break >= 300 ms between voiced frames.
struct WarmupResult { bool pass = false; double voicedS = 0, longestBreakS = 0; };
WarmupResult scoreWarmup(const std::vector<PitchFrame>& f);

// --- S2 range: 5th/95th percentile of confident (clarity >= 0.9) f0; cracks = octave jumps between adjacent frames.
struct RangeResult { bool ok = false; double lowMidi = 0, highMidi = 0, lowHz = 0, highHz = 0; int cracks = 0; std::string lowNote, highNote; };
RangeResult scoreRange(const std::vector<PitchFrame>& f);

// --- S3 pitch match: steady part = after the first 150 ms of voicing.
enum class Tier { Miss, Ok, Good, Great };
struct PitchMatchResult { bool ok = false; double meanCents = 0, sdCents = 0, score = 0; Tier tier = Tier::Miss; };
PitchMatchResult scorePitchMatch(const std::vector<PitchFrame>& f, double targetMidi);

// --- S6 sustain: SD and drift (linear regression) of the cents contour; vibrato from its 3-9 Hz component.
// vibratoExtentCents is peak-to-peak (2 x sinusoid amplitude). hasVibrato = extent >= 20 cents.
struct SustainResult {
  bool ok = false;
  double durationS = 0, sdCents = 0, driftCentsPerS = 0, vibratoRateHz = 0, vibratoExtentCents = 0;
  bool hasVibrato = false;
};
SustainResult scoreSustain(const std::vector<PitchFrame>& f);

// --- S7 maximum phonation time: longest voiced run, unvoiced gaps shorter than `bridgeS` are bridged.
double maxPhonationTimeS(const std::vector<PitchFrame>& f, double bridgeS = 0.150);

// --- T1 speaking pitch / T5 expressiveness (relative to the user's stored baseline).
struct SpeakingStats { bool ok = false; double medianHz = 0, sdSemitones = 0, rangeSemitones = 0; };  // range = p95 - p5
SpeakingStats speakingStats(const std::vector<PitchFrame>& f);
struct Expressiveness { bool ok = false; double sdRatio = 0, rangeRatio = 0; };  // 1.0 = same as baseline
Expressiveness expressiveness(const SpeakingStats& now, const SpeakingStats& baseline);

// --- Takes vs a reference melody.
struct MelodyNote { double startS, endS, midi; };
struct NoteScore { int voicedFrames = 0; double meanCents = 0, pctWithin50 = 0; };
struct TakeScore { std::vector<NoteScore> notes; double pctWithin50 = 0; };  // overall: voiced-frame weighted
TakeScore scoreTake(const std::vector<PitchFrame>& f, const std::vector<MelodyNote>& melody);
struct TakeComparison { TakeScore a, b; };
TakeComparison takeCompare(const std::vector<PitchFrame>& a, const std::vector<PitchFrame>& b, const std::vector<MelodyNote>& melody);

// --- History.
struct SessionRecord {
  std::string exercise;  // "S1".."S7", "T1", "T5"
  std::string dateIso;   // 2026-12-07T10:00:00Z
  double durationS = 0;
  double score = 0;      // 0..100, 0 when the exercise has none
  double targetMidi = 0, meanCents = 0, sdCents = 0, driftCentsPerS = 0, mptS = 0, lowMidi = 0, highMidi = 0, medianHz = 0;
  int cracks = 0;
};
std::string sessionsToJson(const std::vector<SessionRecord>& v);
bool sessionsFromJson(const std::string& text, std::vector<SessionRecord>& out);  // strict; false = untouched

struct PersonalBests {
  double bestPitchScore = 0;   // S3, higher is better, 0 = none
  double bestSustainSd = 0;    // S6, lower is better, 0 = none
  double bestMptS = 0;         // S7, longer is better
  double lowMidi = 0, highMidi = 0;  // S2, widest range seen (0 = none)
  int weekSessions = 0;        // set by the caller via countWeekSessions
};
enum BestFlag { kBestPitch = 1, kBestSustain = 2, kBestMpt = 4, kBestRange = 8 };
int updatePersonalBests(PersonalBests& b, const SessionRecord& s);  // returns BestFlag mask of what improved
int countWeekSessions(const std::vector<SessionRecord>& h, const std::string& nowIso);  // sessions in the 7 days up to now
std::string bestsToJson(const PersonalBests& b);
bool bestsFromJson(const std::string& text, PersonalBests& out);

}  // namespace hlas::coach
