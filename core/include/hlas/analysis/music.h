// Pitch / scale helpers. Note names are English letters with sharps ("A4", "C#3"); MIDI 69 = A4 = 440 Hz.
#pragma once
#include <cmath>
#include <string>

#include "hlas/params.h"

namespace hlas {

inline double hzToMidi(double hz) { return 69.0 + 12.0 * std::log2(hz / 440.0); }
inline double midiToHz(double midi) { return 440.0 * std::exp2((midi - 69.0) / 12.0); }
inline double centsBetween(double hzA, double hzB) { return 1200.0 * std::log2(hzB / hzA); }  // A -> B

// Scale membership of pitch class `pc` (0..11, absolute) for the given key.
inline bool inScale(int pc, int key, AutotuneScale scale) {
  static constexpr bool kMajor[12] = {1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1};
  static constexpr bool kMinor[12] = {1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0};
  const int rel = ((pc - key) % 12 + 12) % 12;
  return scale == AutotuneScale::Major ? kMajor[rel] : scale == AutotuneScale::Minor ? kMinor[rel] : true;
}

// Nearest in-scale MIDI note to a (fractional) midi value.
inline int nearestScaleNote(double midi, int key, AutotuneScale scale) {
  const int r = static_cast<int>(std::lround(midi));
  int best = r;
  double bestD = 1e9;
  for (int c = r - 6; c <= r + 6; ++c) {
    if (!inScale(((c % 12) + 12) % 12, key, scale)) continue;
    const double d = std::fabs(midi - c);
    if (d < bestD) { bestD = d; best = c; }
  }
  return best;
}

// Move `steps` scale degrees (negative = down) from an in-scale note. Chromatic scales use the major scale
// of `key` for harmony (a "third" must not be a semitone).
inline int stepInScale(int midi, int key, AutotuneScale scale, int steps) {
  if (scale == AutotuneScale::Chromatic) scale = AutotuneScale::Major;
  const int dir = steps < 0 ? -1 : 1;
  int n = midi;
  for (int s = steps * dir; s > 0; --s) {
    do { n += dir; } while (!inScale(((n % 12) + 12) % 12, key, scale));
  }
  return n;
}

inline std::string noteName(int midi) {
  static const char* kNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
  const int pc = ((midi % 12) + 12) % 12;
  const int oct = (midi - pc) / 12 - 1;
  return std::string(kNames[pc]) + std::to_string(oct);
}

}  // namespace hlas
