#include "hlas/voice_chain.h"

#include <algorithm>
#include <cmath>

#include "hlas/dsp/denormal_guard.h"
#include "hlas/dsp/util.h"

namespace hlas {
namespace {

constexpr float kFloorDb = -120.0f;
inline float linToDb(float x) { return x > 1e-6f ? 20.0f * std::log10(x) : kFloorDb; }

// Non-finite samples would poison every recursive filter downstream: replace with silence.
inline void sanitize(float* d, int n) {
  for (int i = 0; i < n; ++i) if (!std::isfinite(d[i])) d[i] = 0.0f;
}
// Linear gain ramp over the block (no zipper noise when the user drags a gain).
inline void rampGain(float* d, int n, float& cur, float target) {
  if (cur == target) {
    if (target != 1.0f) for (int i = 0; i < n; ++i) d[i] *= target;
    return;
  }
  const float step = (target - cur) / static_cast<float>(n);
  float g = cur;
  for (int i = 0; i < n; ++i) { g += step; d[i] *= g; }
  cur = target;
}

void applyGate(Gate& g, const ChainParams::Gate& p) {
  g.setThresholdDb(p.thresholdDb); g.setRangeDb(p.rangeDb); g.setAttackMs(p.attackMs);
  g.setHoldMs(p.holdMs); g.setReleaseMs(p.releaseMs);
}
void applyEq(ParametricEq& e, const ChainParams::Eq& p) {
  e.setHpf(p.hpfHz);
  e.setLowShelf({p.lowShelf.freq, p.lowShelf.gainDb, 0.707f, true});
  for (int i = 0; i < ParametricEq::kPeaks; ++i) e.setPeak(i, {p.bands[i].freq, p.bands[i].gainDb, p.bands[i].q, p.bands[i].on});
  e.setHighShelf({p.highShelf.freq, p.highShelf.gainDb, 0.707f, true});
}
void applyComp(Compressor& c, const ChainParams::Comp& p) {
  c.setThresholdDb(p.thresholdDb); c.setRatio(p.ratio); c.setKneeDb(p.kneeDb);
  c.setAttackMs(p.attackMs); c.setReleaseMs(p.releaseMs); c.setMakeupDb(p.makeupDb);
}
void applyLimiter(Limiter& l, const ChainParams::Limiter& p) {
  l.setCeilingDb(p.on ? p.ceilingDb : 0.0f); l.setReleaseMs(p.releaseMs);
}

}  // namespace

// ---------------------------------------------------------------- VoiceChain

void VoiceChain::prepare(double sampleRate, int maxBlock) {
  sr_ = sampleRate;
  maxBlock_ = std::max(1, maxBlock);
  gate_.prepare(sr_, maxBlock_);
  denoiser_.prepare(sr_, maxBlock_);
  deplosive_.prepare(sr_, maxBlock_);
  leveler_.prepare(sr_);
  eq_.prepare(sr_, maxBlock_);
  deesser_.prepare(sr_, maxBlock_);
  comp_.prepare(sr_, maxBlock_);
  sat_.prepare(sr_, maxBlock_);
  effects_.prepare(sr_, maxBlock_);
  limiter_.setLookaheadMs(2.0f);
  limiter_.prepare(sr_, maxBlock_);
  loudness_.prepare(sr_, maxBlock_, true);  // dual mono: matches the stereo-duplicated output

  int sz = 1;
  while (sz < static_cast<int>(sr_ * 2.0) + maxBlock_) sz <<= 1;
  dry_.assign(static_cast<size_t>(sz), 0.0f);
  dryMask_ = sz - 1;
  bypassStep_ = static_cast<float>(1.0 / (0.01 * sr_));  // 10 ms crossfade
  peakDecay_ = 0.3f * static_cast<float>(sr_);
  applied_ = false;
  reset();
  want_ = cur_;
  applyAll();  // the blocks were just re-prepared: push the stored params back into them
}

void VoiceChain::reset() {
  gate_.reset(); denoiser_.reset(); deplosive_.reset(); leveler_.reset(); eq_.reset(); deesser_.reset(); comp_.reset();
  sat_.reset(); effects_.reset(); limiter_.reset(); loudness_.reset();
  std::fill(dry_.begin(), dry_.end(), 0.0f);
  dryPos_ = 0;
  bypassMix_ = bypass_.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
  peakIn_ = peakOut_ = msIn_ = 0.0f;
  lufsCount_ = 0;
  inGain_ = dbToGain(cur_.input.gainDb);
  outGain_ = dbToGain(cur_.output.gainDb);
  delayOld_ = delayNew_ = std::min(latencySamples(), dryMask_);
  delayMix_ = 1.0f;
}

void VoiceChain::applyAll() {
  const ChainParams& p = want_;
  const bool all = !applied_;
  if (all || !(cur_.gate == p.gate)) applyGate(gate_, p.gate);
  if (all || !(cur_.denoise == p.denoise)) {
    denoiser_.setAmount(p.denoise.on ? p.denoise.amount : 0.0f);  // off keeps the (delay-compensated) dry path
    denoiser_.setSpectralReductionDb(p.denoise.spectralReductionDb);
  }
  if (all || !(cur_.leveler == p.leveler)) { leveler_.setTargetDb(p.leveler.targetDb); leveler_.setMaxGainDb(p.leveler.maxGainDb); }
  if (all || !(cur_.deplosive == p.deplosive)) deplosive_.setThresholdDb(p.deplosive.thresholdDb);
  if (all || !(cur_.eq == p.eq)) applyEq(eq_, p.eq);
  if (all || !(cur_.deesser == p.deesser)) {
    deesser_.setCenterHz(p.deesser.freqHz); deesser_.setThresholdDb(p.deesser.thresholdDb);
    deesser_.setMaxReductionDb(p.deesser.maxReductionDb);
  }
  if (all || !(cur_.comp == p.comp)) applyComp(comp_, p.comp);
  if (all || !(cur_.saturation == p.saturation)) {
    sat_.setDriveDb(p.saturation.driveDb);
    sat_.setMix(p.saturation.on ? p.saturation.mix : 0.0f);  // off keeps the delay-compensated dry path
  }
  if (all || !(cur_.effects == p.effects)) effects_.setParams(p.effects);
  if (all || !(cur_.limiter == p.limiter)) applyLimiter(limiter_, p.limiter);
  cur_ = p;
  applied_ = true;
}

void VoiceChain::setParams(const ChainParams& p) {
  want_ = p;
  clampParams(want_);
  applyAll();
}

int VoiceChain::latencySamples() const {
  return denoiser_.latencySamples() + sat_.latencySamples() + effects_.latencySamples() + limiter_.latencySamples();
}

void VoiceChain::process(float* data, int n) {
  if (maxBlock_ <= 0) return;
  DenormalGuard guard;
  while (n > 0) {
    const int c = std::min(n, maxBlock_);
    processChunk(data, c);
    data += c; n -= c;
  }
}

void VoiceChain::processChunk(float* d, int n) {
  // input stage: sanitise, meter raw level, keep a copy for the bypass path
  sanitize(d, n);
  const int base = dryPos_;
  float pk = 0.0f; double ss = 0.0;
  for (int i = 0; i < n; ++i) {
    const float x = d[i];
    dry_[static_cast<size_t>((base + i) & dryMask_)] = x;
    pk = std::max(pk, std::fabs(x)); ss += double(x) * x;
  }
  dryPos_ = (base + n) & dryMask_;
  const float decay = std::exp(-static_cast<float>(n) / peakDecay_);
  peakIn_ = std::max(pk, peakIn_ * decay);
  msIn_ = static_cast<float>(ss / n) + (msIn_ - static_cast<float>(ss / n)) * decay;
  meters.inputPeakDb.store(linToDb(peakIn_), std::memory_order_relaxed);
  meters.inputRmsDb.store(linToDb(std::sqrt(msIn_)), std::memory_order_relaxed);

  // the chain
  const ChainParams& p = cur_;
  rampGain(d, n, inGain_, dbToGain(p.input.gainDb));
  // Denoise first, then the voice leveler, then the gate: a quiet voice from further away is lifted before the gate
  // decides, and the gate sees the cleaned signal (fewer false opens on noise).
  denoiser_.process(d, n);
  if (p.leveler.on) leveler_.process(d, n, denoiser_.active() ? denoiser_.vadProbability() : -1.0f);
  if (p.gate.on) gate_.process(d, n);
  if (p.deplosive.on) deplosive_.process(d, n);
  if (p.eq.on) eq_.process(d, n);
  if (p.deesser.on) deesser_.process(d, n);
  if (p.comp.on) comp_.process(d, n);
  sat_.process(d, n);
  effects_.process(d, n);
  limiter_.process(d, n);
  rampGain(d, n, outGain_, dbToGain(p.output.gainDb));

  meters.gateOpen.store(!p.gate.on || gate_.isOpen(), std::memory_order_relaxed);
  meters.gateGainDb.store(p.gate.on ? gate_.currentGainDb() : 0.0f, std::memory_order_relaxed);
  meters.denoiseVad.store(denoiser_.vadProbability(), std::memory_order_relaxed);
  meters.levelerGainDb.store(p.leveler.on ? leveler_.gainDb() : 0.0f, std::memory_order_relaxed);
  meters.deesserReductionDb.store(p.deesser.on ? deesser_.reductionDb() : 0.0f, std::memory_order_relaxed);
  meters.compGainReductionDb.store(p.comp.on ? comp_.gainReductionDb() : 0.0f, std::memory_order_relaxed);
  meters.limiterReductionDb.store(limiter_.gainReductionDb(), std::memory_order_relaxed);

  // A/B bypass: delay-compensated dry signal, crossfaded. When the chain latency changes (effects toggled) the
  // dry delay moves to the new value through a 10 ms crossfade between the old and new taps.
  const int lat = std::min(latencySamples(), dryMask_);
  if (lat != delayNew_ && delayMix_ >= 1.0f) {  // a change during an unfinished crossfade waits for it to end
    delayOld_ = delayNew_; delayNew_ = lat; delayMix_ = 0.0f; }
  const float target = bypass_.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
  if (bypassMix_ != 0.0f || target != 0.0f) {
    float m = bypassMix_, dm = delayMix_;
    for (int i = 0; i < n; ++i) {
      m = m < target ? std::min(target, m + bypassStep_) : std::max(target, m - bypassStep_);
      dm = std::min(1.0f, dm + bypassStep_);
      float dry = dry_[static_cast<size_t>((base + i - delayNew_) & dryMask_)];
      if (dm < 1.0f) {
        const float old = dry_[static_cast<size_t>((base + i - delayOld_) & dryMask_)];
        dry = old + dm * (dry - old);
      }
      d[i] = m >= 1.0f ? dry : (m <= 0.0f ? d[i] : d[i] + m * (dry - d[i]));
    }
    bypassMix_ = m;
    delayMix_ = dm;
  } else {
    delayMix_ = std::min(1.0f, delayMix_ + bypassStep_ * static_cast<float>(n));
  }

  // output meters
  float po = 0.0f;
  for (int i = 0; i < n; ++i) po = std::max(po, std::fabs(d[i]));
  peakOut_ = std::max(po, peakOut_ * decay);
  meters.outputPeakDb.store(linToDb(peakOut_), std::memory_order_relaxed);
  loudness_.process(d, n);
  lufsCount_ += n;
  if (lufsCount_ >= 480) {  // libebur128 getters are not free at tiny block sizes: refresh every ~10 ms
    lufsCount_ = 0;
    meters.outputMomentaryLufs.store(static_cast<float>(loudness_.momentaryLufs()), std::memory_order_relaxed);
    meters.outputShortTermLufs.store(static_cast<float>(loudness_.shortTermLufs()), std::memory_order_relaxed);
  }
}

// ---------------------------------------------------------------- MonitorChain

void MonitorChain::prepare(double sampleRate, int maxBlock) {
  maxBlock_ = std::max(1, maxBlock);
  gate_.prepare(sampleRate, maxBlock); eq_.prepare(sampleRate, maxBlock); comp_.prepare(sampleRate, maxBlock);
  limiter_.setLookaheadMs(0.5f);
  limiter_.prepare(sampleRate, maxBlock);
  applied_ = false;
  reset();
  const ChainParams keep = cur_;
  setParams(keep);  // re-prepared blocks need the stored params again
}

void MonitorChain::reset() {
  gate_.reset(); eq_.reset(); comp_.reset(); limiter_.reset();
  inGain_ = dbToGain(cur_.input.gainDb);
}

void MonitorChain::setParams(const ChainParams& in) {
  ChainParams p = in;
  clampParams(p);
  const bool all = !applied_;
  if (all || !(cur_.gate == p.gate)) applyGate(gate_, p.gate);
  if (all || !(cur_.eq == p.eq)) applyEq(eq_, p.eq);
  if (all || !(cur_.comp == p.comp)) applyComp(comp_, p.comp);
  if (all || !(cur_.limiter == p.limiter)) applyLimiter(limiter_, p.limiter);
  cur_ = p;
  applied_ = true;
}

void MonitorChain::process(float* d, int n) {
  if (maxBlock_ <= 0) return;
  DenormalGuard guard;
  while (n > 0) {
    const int c = std::min(n, maxBlock_);
    processChunk(d, c);
    d += c; n -= c;
  }
}

void MonitorChain::processChunk(float* d, int n) {
  sanitize(d, n);
  rampGain(d, n, inGain_, dbToGain(cur_.input.gainDb));
  if (cur_.gate.on) gate_.process(d, n);
  if (cur_.eq.on) eq_.process(d, n);
  if (cur_.comp.on) comp_.process(d, n);
  limiter_.process(d, n);
}

}  // namespace hlas
