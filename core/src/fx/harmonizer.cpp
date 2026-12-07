#include "hlas/fx/harmonizer.h"

#include <algorithm>
#include <cmath>

#include "hlas/dsp/util.h"

namespace hlas {

void Harmonizer::prepare(double sampleRate, int maxBlock) {
  maxBlock_ = std::max(1, maxBlock);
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
    voice_[v].setTransposeSemitones(std::clamp(transpose[v], -24.0f, 24.0f));
    voice_[v].setFormantSemitones(0.0f);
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
