// Calibration ("Asistent"): a guided test that measures the user's mic, room and voice from RAW input and
// derives a full ChainParams, then explains in Czech what it set. Not real-time: the engine copies recorded
// audio here from a FIFO on a worker/message thread. Steps can be re-run independently (clearStep).
#pragma once
#include <array>
#include <map>
#include <string>
#include <vector>

#include "hlas/analysis/spectrum.h"
#include "hlas/params.h"

namespace hlas {

enum class CalibStep : int { Level = 0, Silence, Reading, Sibilance, Plosives, Range, Count };

struct StepReport {
  bool ok = false;
  std::string messageCs;  // what was measured, or a retry hint
  std::map<std::string, float> metrics;
};

// Raw measurements (dBFS of the raw input unless stated otherwise); kept so a single step can be re-run.
struct Measurements {
  float speechPeakDb = -120.0f;    // 95th pct of 20 ms frame peaks, Level + Reading
  float noiseFloorDb = -120.0f;    // 10th pct of 20 ms frame RMS, Silence
  float speechRmsDb = -120.0f;     // median RMS of active frames (Level + Reading)
  float snrDb = 0.0f;
  float activeSpeechS = 0.0f;      // Reading
  std::array<float, kThirdOctaves> ltasDb{};    // Reading, active frames
  std::array<float, kThirdOctaves> eqTargetDb{};  // what the EQ fit aimed for (after shape), per band
  float mudExcessDb = 0.0f;        // 200-400 Hz excess over the target
  float sibilanceHz = 0.0f, sibilanceLevelDb = -120.0f;  // 0 = not measured
  float plosivePeakDb = -120.0f, voicedLowDb = -120.0f;  // < 150 Hz, 20 ms frame peaks
  float shortTermMedianDb = -120.0f, loudnessRangeDb = 0.0f;  // Reading after input gain, 400 ms RMS
  float lowMidi = 0.0f, highMidi = 0.0f;  // Range (0 = not measured)
  float verifiedLufs = -120.0f, verifiedPeakDb = -120.0f, residualNoiseDb = -120.0f;  // output of the Verify pass
};

struct CalibrationResult {
  ChainParams params;
  std::vector<std::string> explanationCs;  // 4-7 short sentences with the real numbers
  Measurements m;
  std::vector<float> noiseProfile;  // for Denoiser::setProfile (input-gain scaled); empty if no Silence step
};

// SNR (dB) -> denoise amount: >= 45 dB -> 0.3, <= 20 dB -> 1.0, linear between.
float denoiseAmountForSnr(float snrDb);
// Third-octave target curve (dB relative to 1 kHz) for the profile kind (Speaking/Stream -> Broadcast,
// Singing -> PopVocal).
const std::array<float, kThirdOctaves>& targetCurve(ProfileKind kind);
// Czech number format: decimal comma, Unicode minus (U+2212). e.g. formatCs(-5.25, 1) == "−5,3".
std::string formatCs(double v, int decimals);

class Calibrator {
 public:
  void begin(double sampleRate, ProfileKind kind, const ChainParams& base);
  void addAudio(CalibStep step, const float* x, size_t n);
  void clearStep(CalibStep step) { audio_[idx(step)].clear(); }
  // Sanity checks with a Czech retry hint. A failed step's audio is discarded (record it again).
  StepReport finishStep(CalibStep step);
  // Deterministic. Uses whatever steps have audio; missing measurements keep the base values.
  CalibrationResult compute();

 private:
  static size_t idx(CalibStep s) { return static_cast<size_t>(s); }
  const std::vector<float>& audio(CalibStep s) const { return audio_[idx(s)]; }
  float noiseFloorDb() const;  // from Silence, else estimated from Reading/Level
  double sr_ = 48000.0;
  ProfileKind kind_ = ProfileKind::Speaking;
  ChainParams base_;
  std::array<std::vector<float>, static_cast<size_t>(CalibStep::Count)> audio_;
};

}  // namespace hlas
