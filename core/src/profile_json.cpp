#include "hlas/profile_json.h"
#include "hlas/lang.h"

#include "hlas/json.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <utility>

namespace hlas {

// ---------------------------------------------------------------- clampParams
namespace {
inline void cl(float& v, float lo, float hi) { if (!(v >= lo)) v = lo; else if (v > hi) v = hi; }  // NaN -> lo
inline void ci(int& v, int lo, int hi) { v = std::clamp(v, lo, hi); }
template <class E> void ce(E& v, int lo, int hi) { v = static_cast<E>(std::clamp(static_cast<int>(v), lo, hi)); }
}  // namespace

void clampParams(ChainParams& p) {
  cl(p.input.gainDb, -24, 24);
  cl(p.gate.thresholdDb, -80, -10); cl(p.gate.rangeDb, 0, 60); cl(p.gate.attackMs, 0.1f, 100);
  cl(p.gate.holdMs, 0, 500); cl(p.gate.releaseMs, 5, 2000);
  cl(p.denoise.amount, 0, 1); cl(p.denoise.spectralReductionDb, 0, 30);
  cl(p.deplosive.thresholdDb, -60, 0);
  cl(p.leveler.targetDb, -40, -10); cl(p.leveler.maxGainDb, 0, 18);
  cl(p.eq.hpfHz, 0, 500);
  cl(p.eq.lowShelf.freq, 20, 500); cl(p.eq.lowShelf.gainDb, -18, 18);
  for (auto& b : p.eq.bands) { cl(b.freq, 20, 20000); cl(b.gainDb, -18, 18); cl(b.q, 0.1f, 18); }
  cl(p.eq.highShelf.freq, 1000, 20000); cl(p.eq.highShelf.gainDb, -18, 18);
  cl(p.deesser.freqHz, 3000, 10000); cl(p.deesser.thresholdDb, -60, 0); cl(p.deesser.maxReductionDb, 0, 20);
  cl(p.comp.thresholdDb, -60, 0); cl(p.comp.ratio, 1, 20); cl(p.comp.kneeDb, 0, 24);
  cl(p.comp.attackMs, 0.1f, 200); cl(p.comp.releaseMs, 5, 2000); cl(p.comp.makeupDb, 0, 24);
  cl(p.saturation.driveDb, 0, 24); cl(p.saturation.mix, 0, 1);
  auto& e = p.effects;
  cl(e.pitch.semitones, -12, 12); cl(e.pitch.formantSemitones, -12, 12);
  ci(e.autotune.key, 0, 11); ce(e.autotune.scale, 0, 2); cl(e.autotune.retuneMs, 0, 500);
  cl(e.autotune.amount, 0, 1); cl(e.autotune.humanize, 0, 1);
  for (auto& v : e.harmonizer.voices) { ci(v.interval, -7, 7); cl(v.gainDb, -24, 6); }
  ce(e.reverb.type, 0, 2); cl(e.reverb.sizeS, 0.1f, 10); cl(e.reverb.damping, 0, 1);
  cl(e.reverb.preDelayMs, 0, 200); cl(e.reverb.mix, 0, 1);
  ce(e.voiceFx.type, 0, 6); cl(e.voiceFx.amount, 0, 1);
  cl(p.limiter.ceilingDb, -12, 0); cl(p.limiter.releaseMs, 5, 1000);
  cl(p.output.gainDb, -24, 0);  // <= 0 so the limiter ceiling always holds
  cl(p.output.targetLufs, -30, -6);
  cl(p.macro.shape, 0, 1); cl(p.macro.intensity, 0, 1);
}

// ---------------------------------------------------------------- JSON value tree (see hlas/json.h)
namespace {
// One field list for both directions: save writes into the tree, load reads whatever keys are present.
struct Io {
  bool save;
  Json* cur;

  void f(const char* k, float& v) {
    if (save) { cur->set(k, Json::Num).num = v; return; }
    if (Json* n = cur->find(k); n && n->type == Json::Num) v = static_cast<float>(std::clamp(n->num, -3e38, 3e38));
  }
  void i(const char* k, int& v) {
    if (save) { cur->set(k, Json::Num).num = v; return; }
    if (Json* n = cur->find(k); n && n->type == Json::Num)
      v = static_cast<int>(std::clamp(std::floor(n->num + 0.5), -1e6, 1e6));
  }
  void b(const char* k, bool& v) {
    if (save) { cur->set(k, Json::Bool).b = v; return; }
    if (Json* n = cur->find(k); n && n->type == Json::Bool) v = n->b;
  }
  template <class E> void e(const char* k, E& v) { int x = static_cast<int>(v); i(k, x); v = static_cast<E>(x); }
  template <class F> void obj(const char* k, F fn) {
    Json* child = save ? &cur->set(k, Json::Obj) : cur->find(k);
    if (!child || child->type != Json::Obj) return;
    Json* prev = cur; cur = child; fn(); cur = prev;
  }
  template <class F> void arr(const char* k, int n, F fn) {  // fn(i) runs with cur = element object
    Json* a = save ? &cur->set(k, Json::Arr) : cur->find(k);
    if (!a || a->type != Json::Arr) return;
    if (save) a->arr.resize(static_cast<size_t>(n));
    Json* prev = cur;
    for (int idx = 0; idx < n && idx < static_cast<int>(a->arr.size()); ++idx) {
      Json& el = a->arr[static_cast<size_t>(idx)];
      if (save) el.type = Json::Obj;
      if (el.type != Json::Obj) continue;
      cur = &el; fn(idx);
    }
    cur = prev;
  }
};

void io(Io& x, ChainParams& p) {
  x.obj("input", [&] { x.f("gainDb", p.input.gainDb); });
  x.obj("gate", [&] {
    x.b("on", p.gate.on); x.f("thresholdDb", p.gate.thresholdDb); x.f("rangeDb", p.gate.rangeDb);
    x.f("attackMs", p.gate.attackMs); x.f("holdMs", p.gate.holdMs); x.f("releaseMs", p.gate.releaseMs);
  });
  x.obj("denoise", [&] {
    x.b("on", p.denoise.on); x.f("amount", p.denoise.amount); x.f("spectralReductionDb", p.denoise.spectralReductionDb);
  });
  x.obj("leveler", [&] { x.b("on", p.leveler.on); x.f("targetDb", p.leveler.targetDb); x.f("maxGainDb", p.leveler.maxGainDb); });
  x.obj("deplosive", [&] { x.b("on", p.deplosive.on); x.f("thresholdDb", p.deplosive.thresholdDb); });
  x.obj("eq", [&] {
    x.b("on", p.eq.on); x.f("hpfHz", p.eq.hpfHz);
    x.obj("lowShelf", [&] { x.f("freq", p.eq.lowShelf.freq); x.f("gainDb", p.eq.lowShelf.gainDb); });
    x.arr("bands", 6, [&](int k) {
      auto& b = p.eq.bands[k];
      x.b("on", b.on); x.f("freq", b.freq); x.f("gainDb", b.gainDb); x.f("q", b.q);
    });
    x.obj("highShelf", [&] { x.f("freq", p.eq.highShelf.freq); x.f("gainDb", p.eq.highShelf.gainDb); });
  });
  x.obj("deesser", [&] {
    x.b("on", p.deesser.on); x.f("freqHz", p.deesser.freqHz); x.f("thresholdDb", p.deesser.thresholdDb);
    x.f("maxReductionDb", p.deesser.maxReductionDb);
  });
  x.obj("comp", [&] {
    x.b("on", p.comp.on); x.f("thresholdDb", p.comp.thresholdDb); x.f("ratio", p.comp.ratio);
    x.f("kneeDb", p.comp.kneeDb); x.f("attackMs", p.comp.attackMs); x.f("releaseMs", p.comp.releaseMs);
    x.f("makeupDb", p.comp.makeupDb);
  });
  x.obj("saturation", [&] { x.b("on", p.saturation.on); x.f("driveDb", p.saturation.driveDb); x.f("mix", p.saturation.mix); });
  x.obj("effects", [&] {
    auto& e = p.effects;
    x.obj("pitch", [&] {
      x.b("on", e.pitch.on); x.f("semitones", e.pitch.semitones); x.f("formantSemitones", e.pitch.formantSemitones);
      x.b("preserveFormant", e.pitch.preserveFormant);
    });
    x.obj("autotune", [&] {
      x.b("on", e.autotune.on); x.i("key", e.autotune.key); x.e("scale", e.autotune.scale);
      x.f("retuneMs", e.autotune.retuneMs); x.f("amount", e.autotune.amount); x.f("humanize", e.autotune.humanize);
    });
    x.obj("harmonizer", [&] {
      x.b("on", e.harmonizer.on);
      x.arr("voices", 2, [&](int k) {
        auto& v = e.harmonizer.voices[k];
        x.b("on", v.on); x.i("interval", v.interval); x.f("gainDb", v.gainDb);
      });
    });
    x.obj("reverb", [&] {
      x.b("on", e.reverb.on); x.e("type", e.reverb.type); x.f("sizeS", e.reverb.sizeS);
      x.f("damping", e.reverb.damping); x.f("preDelayMs", e.reverb.preDelayMs); x.f("mix", e.reverb.mix);
    });
    x.obj("voiceFx", [&] { x.e("type", e.voiceFx.type); x.f("amount", e.voiceFx.amount); });
  });
  x.obj("limiter", [&] { x.b("on", p.limiter.on); x.f("ceilingDb", p.limiter.ceilingDb); x.f("releaseMs", p.limiter.releaseMs); });
  x.obj("output", [&] { x.f("gainDb", p.output.gainDb); x.f("targetLufs", p.output.targetLufs); });
  x.obj("macro", [&] { x.f("shape", p.macro.shape); x.f("intensity", p.macro.intensity); });
}

const char* kKindNames[] = {"singing", "speaking", "stream"};

}  // namespace

std::string profileToJson(const Profile& pr) {
  Json root; root.type = Json::Obj;
  root.set("version", Json::Num).num = 1;
  root.set("name", Json::Str).str = pr.name;
  root.set("kind", Json::Str).str = kKindNames[std::clamp(static_cast<int>(pr.kind), 0, 2)];
  root.set("createdIso", Json::Str).str = pr.createdIso;
  root.set("micNote", Json::Str).str = pr.micNote;
  ChainParams cp = pr.params;
  Io x{true, &root.set("params", Json::Obj)};
  io(x, cp);
  std::string out;
  writeJson(out, root, 0);
  out += '\n';
  return out;
}

bool profileFromJson(const std::string& text, Profile& out) {
  Json root;
  if (!parseJson(text, root) || root.type != Json::Obj) return false;
  Profile p;
  auto str = [&](const char* k, std::string& dst) {
    if (Json* n = root.find(k); n && n->type == Json::Str) dst = n->str;
  };
  str("name", p.name); str("createdIso", p.createdIso); str("micNote", p.micNote);
  if (Json* n = root.find("kind"); n && n->type == Json::Str)
    for (int k = 0; k < 3; ++k) if (n->str == kKindNames[k]) p.kind = static_cast<ProfileKind>(k);
  if (Json* pj = root.find("params"); pj && pj->type == Json::Obj) {
    Io x{false, pj};
    io(x, p.params);
  }
  clampParams(p.params);
  out = std::move(p);
  return true;
}

// ---------------------------------------------------------------- factory profiles
std::vector<Profile> builtinProfiles() {
  std::vector<Profile> v(3);

  Profile& sing = v[0];  // Zpěv
  sing.name = L("Zpěv", "Singing"); sing.kind = ProfileKind::Singing;
  {
    auto& p = sing.params;
    p.gate.thresholdDb = -55.0f; p.gate.releaseMs = 250.0f;
    p.denoise.amount = 0.5f;
    p.eq.hpfHz = 70.0f;
    p.deesser.thresholdDb = -26.0f;
    p.comp.ratio = 2.5f; p.comp.thresholdDb = -22.0f; p.comp.attackMs = 15.0f; p.comp.releaseMs = 150.0f; p.comp.makeupDb = 3.0f;
    p.effects.reverb.on = true; p.effects.reverb.type = ReverbType::Plate; p.effects.reverb.mix = 0.15f;
    p.effects.reverb.sizeS = 1.5f; p.effects.reverb.preDelayMs = 25.0f;  // vocal reverb: decay 0.8-1.6 s, pre-delay 20-40 ms (Meshplugins, 2026)
    p.macro.shape = 0.5f; p.macro.intensity = 0.4f;
  }

  Profile& talk = v[1];  // Mluvení: the ChainParams defaults
  talk.name = L("Mluvení", "Talking"); talk.kind = ProfileKind::Speaking;
  {
    // Uncalibrated "broadcast voice": a little chest (120 Hz), presence (3.5 kHz) and air, levelled and loud enough.
    auto& p = talk.params;
    p.leveler.on = true; p.leveler.targetDb = -20.0f;
    p.eq.lowShelf.gainDb = 2.0f; p.eq.bands[1].gainDb = 2.0f; p.eq.highShelf.gainDb = 1.5f;
    p.comp.ratio = 3.5f; p.comp.makeupDb = 6.0f;
  }

  Profile& stream = v[2];  // Stream
  stream.name = "Stream"; stream.kind = ProfileKind::Stream;
  {
    auto& p = stream.params;
    p.denoise.amount = 0.85f;
    p.leveler.on = true; p.leveler.targetDb = -19.0f;
    p.eq.lowShelf.gainDb = 2.5f; p.eq.bands[1].gainDb = 2.5f; p.eq.highShelf.gainDb = 2.0f;
    p.comp.makeupDb = std::max(p.comp.makeupDb, 7.0f);
    p.comp.ratio = 4.0f; p.comp.thresholdDb = -24.0f; p.comp.makeupDb = 5.0f;
    p.saturation.on = true; p.saturation.driveDb = 3.0f; p.saturation.mix = 0.25f;
    p.output.targetLufs = -16.0f;
    p.macro.intensity = 0.6f;
  }
  for (auto& pr : v) clampParams(pr.params);
  return v;
}

}  // namespace hlas
