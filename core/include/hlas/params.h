// ChainParams: the single source of truth for the voice chain + effects settings. Plain, trivially copyable
// (UI -> audio via TripleBuffer). Profile-level data that needs strings lives in Profile (profile_json.h).
// Defaults are a sane "Mluveni" (speaking) voice. All ranges are enforced by clampParams().
#pragma once
#include <type_traits>

namespace hlas {

enum class ProfileKind : int { Singing = 0, Speaking = 1, Stream = 2 };
enum class AutotuneScale : int { Chromatic = 0, Major = 1, Minor = 2 };
enum class ReverbType : int { Room = 0, Hall = 1, Plate = 2 };
enum class VoiceFxType : int { None = 0, Robot, Radio, Telephone, Megaphone, Bitcrush, Demon };

struct EqBandParams {
  bool on = false;
  float freq = 1000.0f, gainDb = 0.0f, q = 1.0f;
  bool operator==(const EqBandParams&) const = default;
};
struct ShelfParams {
  float freq = 120.0f, gainDb = 0.0f;
  bool operator==(const ShelfParams&) const = default;
};
struct HarmonyVoice {
  bool on = false;
  int interval = 2;  // scale steps, -7..7
  float gainDb = -6.0f;
  bool operator==(const HarmonyVoice&) const = default;
};

struct EffectsParams {
  struct Pitch {
    bool on = false;
    float semitones = 0.0f, formantSemitones = 0.0f;
    bool preserveFormant = true;
    bool operator==(const Pitch&) const = default;
  } pitch;
  struct Autotune {
    bool on = false;
    int key = 0;  // 0..11, C = 0
    AutotuneScale scale = AutotuneScale::Chromatic;
    float retuneMs = 30.0f, amount = 1.0f, humanize = 0.0f;
    bool operator==(const Autotune&) const = default;
  } autotune;
  struct Harmonizer {
    bool on = false;
    HarmonyVoice voices[2] = {{false, 2, -6.0f}, {false, 4, -9.0f}};
    bool operator==(const Harmonizer&) const = default;
  } harmonizer;
  struct Reverb {
    bool on = false;
    ReverbType type = ReverbType::Room;
    float sizeS = 1.2f;  // decay time in seconds
    float damping = 0.5f, preDelayMs = 25.0f, mix = 0.15f;
    bool operator==(const Reverb&) const = default;
  } reverb;
  struct VoiceFx {
    VoiceFxType type = VoiceFxType::None;
    float amount = 0.5f;
    bool operator==(const VoiceFx&) const = default;
  } voiceFx;
  bool operator==(const EffectsParams&) const = default;
};

struct ChainParams {
  struct Input {
    float gainDb = 0.0f;
    bool operator==(const Input&) const = default;
  } input;
  struct Gate {
    bool on = true;
    float thresholdDb = -50.0f, rangeDb = 30.0f /* attenuation depth, positive */, attackMs = 1.0f, holdMs = 50.0f,
          releaseMs = 150.0f;
    bool operator==(const Gate&) const = default;
  } gate;
  struct Denoise {
    bool on = true;
    float amount = 0.75f;
    float spectralReductionDb = 12.0f;  // 0..30 (deeper floors start to sound watery / robotic)
    bool operator==(const Denoise&) const = default;
  } denoise;
  struct Leveler {  // voice-only AGC: keeps your level when you move away from the mic
    bool on = false;
    float targetDb = -23.0f, maxGainDb = 12.0f;
    bool operator==(const Leveler&) const = default;
  } leveler;
  struct Deplosive {
    bool on = true;
    float thresholdDb = -30.0f;
    bool operator==(const Deplosive&) const = default;
  } deplosive;
  struct Eq {
    bool on = true;
    float hpfHz = 80.0f;  // 0 = off
    ShelfParams lowShelf{120.0f, 0.0f};
    EqBandParams bands[6] = {{true, 300.0f, -2.0f, 1.0f},  {true, 3500.0f, 1.5f, 1.0f}, {false, 1000.0f, 0.0f, 1.0f},
                             {false, 1000.0f, 0.0f, 1.0f}, {false, 1000.0f, 0.0f, 1.0f}, {false, 1000.0f, 0.0f, 1.0f}};
    ShelfParams highShelf{8000.0f, 0.0f};
    bool operator==(const Eq&) const = default;
  } eq;
  struct DeEsser {
    bool on = true;
    float freqHz = 6000.0f, thresholdDb = -28.0f, maxReductionDb = 8.0f;
    bool operator==(const DeEsser&) const = default;
  } deesser;
  struct Comp {
    bool on = true;
    float thresholdDb = -20.0f, ratio = 3.0f, kneeDb = 6.0f, attackMs = 10.0f, releaseMs = 120.0f, makeupDb = 3.0f;
    bool operator==(const Comp&) const = default;
  } comp;
  struct Saturation {
    bool on = false;
    float driveDb = 3.0f, mix = 0.3f;
    bool operator==(const Saturation&) const = default;
  } saturation;
  EffectsParams effects;
  struct Limiter {
    bool on = true;  // off = ceiling 0 dBFS (latency stays constant)
    float ceilingDb = -1.0f, releaseMs = 80.0f;
    bool operator==(const Limiter&) const = default;
  } limiter;
  struct Output {
    float gainDb = 0.0f;
    float targetLufs = -16.0f;  // informational (calibration / loudness UI)
    bool operator==(const Output&) const = default;
  } output;
  struct Macro {  // informational; calibration uses them
    float shape = 0.7f, intensity = 0.5f;
    bool operator==(const Macro&) const = default;
  } macro;
  bool operator==(const ChainParams&) const = default;
};

static_assert(std::is_trivially_copyable_v<ChainParams>, "ChainParams must stay trivially copyable");

// Clamps every field to its documented range (NaN -> range minimum). Allocation free.
void clampParams(ChainParams& p);

}  // namespace hlas
