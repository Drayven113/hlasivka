#include "hlas/profile_json.h"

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
  cl(p.output.gainDb, -24, 24); cl(p.output.targetLufs, -30, -6);
  cl(p.macro.shape, 0, 1); cl(p.macro.intensity, 0, 1);
}

// ---------------------------------------------------------------- JSON value tree
namespace {

struct Json {
  enum Type { Null, Bool, Num, Str, Arr, Obj } type = Null;
  bool b = false;
  double num = 0.0;
  std::string str;
  std::vector<Json> arr;
  std::vector<std::pair<std::string, Json>> obj;

  Json* find(const char* key) {
    for (auto& kv : obj) if (kv.first == key) return &kv.second;
    return nullptr;
  }
  Json& set(const char* key, Type t) { obj.emplace_back(key, Json{}); obj.back().second.type = t; return obj.back().second; }
};

// Strict recursive-descent parser. Depth-limited; any error -> false.
class Parser {
 public:
  explicit Parser(const std::string& s) : s_(s) {}
  bool parse(Json& out) {
    ws();
    if (!value(out, 0)) return false;
    ws();
    return pos_ == s_.size();
  }

 private:
  static constexpr int kMaxDepth = 32;
  const std::string& s_;
  size_t pos_ = 0;

  void ws() { while (pos_ < s_.size() && (s_[pos_] == ' ' || s_[pos_] == '\t' || s_[pos_] == '\n' || s_[pos_] == '\r')) ++pos_; }
  bool lit(const char* w) {
    const size_t n = std::strlen(w);
    if (s_.compare(pos_, n, w) != 0) return false;
    pos_ += n; return true;
  }
  bool value(Json& v, int depth) {
    if (depth > kMaxDepth || pos_ >= s_.size()) return false;
    const char c = s_[pos_];
    if (c == '{') return object(v, depth);
    if (c == '[') return array(v, depth);
    if (c == '"') { v.type = Json::Str; return string(v.str); }
    if (c == 't') { v.type = Json::Bool; v.b = true; return lit("true"); }
    if (c == 'f') { v.type = Json::Bool; v.b = false; return lit("false"); }
    if (c == 'n') { v.type = Json::Null; return lit("null"); }
    return number(v);
  }
  bool number(Json& v) {
    const size_t start = pos_;
    if (pos_ < s_.size() && s_[pos_] == '-') ++pos_;
    const size_t digits = pos_;
    while (pos_ < s_.size() && std::strchr("0123456789.eE+-", s_[pos_]) && s_[pos_]) ++pos_;
    if (pos_ == digits || !(s_[digits] >= '0' && s_[digits] <= '9')) return false;
    if (s_[digits] == '0' && pos_ - digits > 1 && s_[digits + 1] >= '0' && s_[digits + 1] <= '9') return false;  // leading zero
    double d = 0.0;
    const auto r = std::from_chars(s_.data() + start, s_.data() + pos_, d);
    if (r.ec != std::errc() || r.ptr != s_.data() + pos_ || !std::isfinite(d)) return false;
    v.type = Json::Num; v.num = d;
    return true;
  }
  static void utf8(std::string& o, unsigned cp) {
    if (cp < 0x80) o += static_cast<char>(cp);
    else if (cp < 0x800) { o += static_cast<char>(0xC0 | (cp >> 6)); o += static_cast<char>(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { o += static_cast<char>(0xE0 | (cp >> 12)); o += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); o += static_cast<char>(0x80 | (cp & 0x3F)); }
    else { o += static_cast<char>(0xF0 | (cp >> 18)); o += static_cast<char>(0x80 | ((cp >> 12) & 0x3F)); o += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); o += static_cast<char>(0x80 | (cp & 0x3F)); }
  }
  bool hex4(unsigned& cp) {
    if (pos_ + 4 > s_.size()) return false;
    cp = 0;
    for (int i = 0; i < 4; ++i) {
      const char h = s_[pos_++];
      cp <<= 4;
      if (h >= '0' && h <= '9') cp |= static_cast<unsigned>(h - '0');
      else if (h >= 'a' && h <= 'f') cp |= static_cast<unsigned>(h - 'a' + 10);
      else if (h >= 'A' && h <= 'F') cp |= static_cast<unsigned>(h - 'A' + 10);
      else return false;
    }
    return true;
  }
  bool string(std::string& out) {
    ++pos_;  // opening quote
    out.clear();
    while (pos_ < s_.size()) {
      const unsigned char c = static_cast<unsigned char>(s_[pos_++]);
      if (c == '"') return true;
      if (c < 0x20) return false;
      if (c != '\\') { out += static_cast<char>(c); continue; }
      if (pos_ >= s_.size()) return false;
      switch (s_[pos_++]) {
        case '"': out += '"'; break;
        case '\\': out += '\\'; break;
        case '/': out += '/'; break;
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'n': out += '\n'; break;
        case 'r': out += '\r'; break;
        case 't': out += '\t'; break;
        case 'u': {
          unsigned cp;
          if (!hex4(cp)) return false;
          if (cp >= 0xD800 && cp < 0xDC00) {  // high surrogate needs a low one
            unsigned lo;
            if (!lit("\\u") || !hex4(lo) || lo < 0xDC00 || lo > 0xDFFF) return false;
            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
          } else if (cp >= 0xDC00 && cp <= 0xDFFF) return false;
          utf8(out, cp);
          break;
        }
        default: return false;
      }
    }
    return false;  // unterminated
  }
  bool array(Json& v, int depth) {
    v.type = Json::Arr; ++pos_; ws();
    if (pos_ < s_.size() && s_[pos_] == ']') { ++pos_; return true; }
    for (;;) {
      v.arr.emplace_back();
      ws();
      if (!value(v.arr.back(), depth + 1)) return false;
      ws();
      if (pos_ >= s_.size()) return false;
      if (s_[pos_] == ',') { ++pos_; continue; }
      if (s_[pos_] == ']') { ++pos_; return true; }
      return false;
    }
  }
  bool object(Json& v, int depth) {
    v.type = Json::Obj; ++pos_; ws();
    if (pos_ < s_.size() && s_[pos_] == '}') { ++pos_; return true; }
    for (;;) {
      ws();
      if (pos_ >= s_.size() || s_[pos_] != '"') return false;
      std::string key;
      if (!string(key)) return false;
      ws();
      if (pos_ >= s_.size() || s_[pos_++] != ':') return false;
      ws();
      v.obj.emplace_back(std::move(key), Json{});
      if (!value(v.obj.back().second, depth + 1)) return false;
      ws();
      if (pos_ >= s_.size()) return false;
      if (s_[pos_] == ',') { ++pos_; continue; }
      if (s_[pos_] == '}') { ++pos_; return true; }
      return false;
    }
  }
};

void writeString(std::string& o, const std::string& s) {
  o += '"';
  for (const unsigned char c : s) {
    switch (c) {
      case '"': o += "\\\""; break;
      case '\\': o += "\\\\"; break;
      case '\n': o += "\\n"; break;
      case '\r': o += "\\r"; break;
      case '\t': o += "\\t"; break;
      default:
        if (c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += static_cast<char>(c);
    }
  }
  o += '"';
}

void write(std::string& o, const Json& j, int indent) {
  const std::string pad(static_cast<size_t>(indent) * 2, ' '), pad2(static_cast<size_t>(indent + 1) * 2, ' ');
  switch (j.type) {
    case Json::Null: o += "null"; break;
    case Json::Bool: o += j.b ? "true" : "false"; break;
    case Json::Num: {
      char b[40];
      const auto r = std::to_chars(b, b + sizeof b, j.num);  // shortest round-trip, locale independent
      o.append(b, r.ptr);
      break;
    }
    case Json::Str: writeString(o, j.str); break;
    case Json::Arr:
      o += '[';
      for (size_t i = 0; i < j.arr.size(); ++i) { if (i) o += ", "; write(o, j.arr[i], indent + 1); }
      o += ']';
      break;
    case Json::Obj:
      if (j.obj.empty()) { o += "{}"; break; }
      o += "{\n";
      for (size_t i = 0; i < j.obj.size(); ++i) {
        o += pad2; writeString(o, j.obj[i].first); o += ": "; write(o, j.obj[i].second, indent + 1);
        o += i + 1 < j.obj.size() ? ",\n" : "\n";
      }
      o += pad + "}";
      break;
  }
}

// One field list for both directions: save writes into the tree, load reads whatever keys are present.
struct Io {
  bool save;
  Json* cur;

  void f(const char* k, float& v) {
    if (save) { cur->set(k, Json::Num).num = v; return; }
    if (Json* n = cur->find(k); n && n->type == Json::Num) v = static_cast<float>(n->num);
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
  write(out, root, 0);
  out += '\n';
  return out;
}

bool profileFromJson(const std::string& text, Profile& out) {
  Json root;
  if (!Parser(text).parse(root) || root.type != Json::Obj) return false;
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
  sing.name = "Zpěv"; sing.kind = ProfileKind::Singing;
  {
    auto& p = sing.params;
    p.gate.thresholdDb = -55.0f; p.gate.releaseMs = 250.0f;
    p.denoise.amount = 0.5f;
    p.eq.hpfHz = 70.0f;
    p.deesser.thresholdDb = -26.0f;
    p.comp.ratio = 2.5f; p.comp.thresholdDb = -22.0f; p.comp.attackMs = 15.0f; p.comp.releaseMs = 150.0f; p.comp.makeupDb = 3.0f;
    p.effects.reverb.on = true; p.effects.reverb.type = ReverbType::Plate; p.effects.reverb.mix = 0.15f;
    p.effects.reverb.sizeS = 1.8f;
    p.macro.shape = 0.5f; p.macro.intensity = 0.4f;
  }

  Profile& talk = v[1];  // Mluvení: the ChainParams defaults
  talk.name = "Mluvení"; talk.kind = ProfileKind::Speaking;
  talk.params.comp.ratio = 3.0f; talk.params.denoise.amount = 0.8f; talk.params.deesser.on = true;
  talk.params.effects.reverb.on = false;

  Profile& stream = v[2];  // Stream
  stream.name = "Stream"; stream.kind = ProfileKind::Stream;
  {
    auto& p = stream.params;
    p.denoise.amount = 0.9f;
    p.comp.ratio = 4.0f; p.comp.thresholdDb = -24.0f; p.comp.makeupDb = 5.0f;
    p.saturation.on = true; p.saturation.driveDb = 3.0f; p.saturation.mix = 0.25f;
    p.output.targetLufs = -16.0f;
    p.macro.intensity = 0.6f;
  }
  for (auto& pr : v) clampParams(pr.params);
  return v;
}

}  // namespace hlas
