#include "hlas/fx/harmonizer.h"

#include <algorithm>
#include <cmath>

#include "hlas/dsp/util.h"

namespace hlas {

void Harmonizer::prepare(double sampleRate, int maxBlock) {
  maxBlock_ = std::max(1, maxBlock);
  sr_ = sampleRate;
  tmp_.assign(static_cast<size_t>(maxBlock_), 0.0f);
  for (auto& v : voice_) { v.prepare(sampleRate, maxBlock_); v.setWetOnly(true); }
  reset();
}

void Harmonizer::reset() {
  for (auto& v : voice_) v.reset();
  gain_[0] = gain_[1] = 0.0f;
}

void Harmonizer::process(const float* in, float* mix, int n, const EffectsParams::Harmonizer& p,
                         const float transpose[2], bool voiced) {
  for (int v = 0; v < 2; ++v) {
    const bool on = p.on && p.voices[v].on;
    if (!on && gain_[v] <= 0.0f && !voice_[v].running()) continue;  // fully idle
    // A real second singer differs in timbre and drifts a little: formant follows the interval partly, and a
    // slow +-6 cent wobble (different rate per voice) removes the static "robot copy" sound.
    phase_[v] = std::fmod(phase_[v] + 6.2831853 * (0.55 + 0.23 * v) * n / sr_, 6.2831853);
    const float wobble = 0.06f * static_cast<float>(std::sin(phase_[v]));
    voice_[v].setTransposeSemitones(std::clamp(transpose[v] + wobble, -24.0f, 24.0f));
    voice_[v].setFormantSemitones(std::clamp(0.3f * transpose[v], -3.0f, 3.0f));
    voice_[v].setPreserveFormant(true);
    voice_[v].process(in, tmp_.data(), n, on, true);
    const float target = on && voiced ? dbToGain(p.voices[v].gainDb) : 0.0f;
    const float step = (target - gain_[v]) / static_cast<float>(n);
    float g = gain_[v];
    for (int i = 0; i < n; ++i) { g += step; mix[i] += g * tmp_[static_cast<size_t>(i)]; }
    gain_[v] = target;
  }
}

}  // namespace hlas
