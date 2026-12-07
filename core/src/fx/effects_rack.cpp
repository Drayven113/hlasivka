#include "hlas/fx/effects_rack.h"

#include <algorithm>

#include "hlas/analysis/music.h"

namespace hlas {

void EffectsRack::prepare(double sampleRate, int maxBlock) {
  maxBlock_ = std::max(1, maxBlock);
  in_.assign(static_cast<size_t>(maxBlock_), 0.0f);
  demonBuf_.assign(static_cast<size_t>(maxBlock_), 0.0f);
  main_.prepare(sampleRate, maxBlock_);
  demon_.prepare(sampleRate, maxBlock_);
  autotune_.prepare(sampleRate);
  harmonizer_.prepare(sampleRate, maxBlock_);
  voiceFx_.prepare(sampleRate, maxBlock_);
  reverb_.prepare(sampleRate, maxBlock_);
  setParams(cur_);
  reset();
}

void EffectsRack::reset() {
  main_.reset(); demon_.reset(); autotune_.reset(); harmonizer_.reset(); voiceFx_.reset(); reverb_.reset();
  detRunning_ = false;
}

void EffectsRack::setParams(const EffectsParams& p) {
  cur_ = p;
  const bool harm = p.harmonizer.on && (p.harmonizer.voices[0].on || p.harmonizer.voices[1].on);
  const bool mainOn = p.autotune.on || (p.pitch.on && (p.pitch.semitones != 0.0f || p.pitch.formantSemitones != 0.0f));
  needDelay_ = mainOn || harm || p.voiceFx.type == VoiceFxType::Demon;
  latency_ = needDelay_ ? main_.latencySamples() : 0;
  autotune_.setParams(p.autotune);
  voiceFx_.setParams(p.voiceFx);
  reverb_.setParams(p.reverb);
}

void EffectsRack::process(float* d, int n) {
  while (n > 0) {
    const int c = std::min(n, maxBlock_);
    processChunk(d, c);
    d += c; n -= c;
  }
}

void EffectsRack::processChunk(float* d, int n) {
  const EffectsParams& e = cur_;
  const bool harm = e.harmonizer.on && (e.harmonizer.voices[0].on || e.harmonizer.voices[1].on);
  const bool needDet = e.autotune.on || harm;
  if (needDet) {
    autotune_.analyze(d, n);
    detRunning_ = true;
    meters.detectedMidi.store(autotune_.detectedMidi(), std::memory_order_relaxed);
    meters.detectedCents.store(autotune_.detectedCents(), std::memory_order_relaxed);
    meters.voiced.store(autotune_.voiced(), std::memory_order_relaxed);
  } else if (detRunning_) {
    autotune_.reset();
    detRunning_ = false;
    meters.voiced.store(false, std::memory_order_relaxed);
  }

  const float pitchSt = e.pitch.on ? e.pitch.semitones : 0.0f;
  const float formantSt = e.pitch.on ? e.pitch.formantSemitones : 0.0f;
  const float mainSt = pitchSt + (e.autotune.on ? autotune_.correctionSemitones() : 0.0f);
  const bool mainActive = e.autotune.on || (e.pitch.on && (pitchSt != 0.0f || formantSt != 0.0f));

  std::copy(d, d + n, in_.begin());
  main_.setTransposeSemitones(mainSt);
  main_.setFormantSemitones(formantSt);
  main_.setPreserveFormant(!e.pitch.on || e.pitch.preserveFormant);
  main_.process(in_.data(), d, n, mainActive, needDelay_);

  {  // always called: idle voices cost nothing, switched-off voices fade out
    float tr[2] = {0.0f, 0.0f};
    if (autotune_.voiced()) {
      // voice = interval scale-steps above the (hysteresis-stable) target note; relative to the detected pitch
      // when autotune corrects the lead voice too, else relative to the sung pitch
      const int base = autotune_.targetMidi();
      for (int v = 0; v < 2; ++v) {
        const int step = stepInScale(base, e.autotune.key, e.autotune.scale, e.harmonizer.voices[v].interval);
        tr[v] = pitchSt + static_cast<float>(step - base) +
                (e.autotune.on ? static_cast<float>(base) - autotune_.detectedMidi() : 0.0f);
      }
    }
    harmonizer_.process(in_.data(), d, n, e.harmonizer, tr, autotune_.voiced());
  }

  // Demon's shifter always sees the input so its history is current when it is switched on.
  const bool demon = e.voiceFx.type == VoiceFxType::Demon;
  demon_.setTransposeSemitones(mainSt - 7.0f);
  demon_.setFormantSemitones(formantSt - 4.0f);
  demon_.setPreserveFormant(true);
  demon_.process(in_.data(), demonBuf_.data(), n, demon, needDelay_);
  voiceFx_.process(d, n, demonBuf_.data());

  reverb_.process(d, n);
}

}  // namespace hlas
