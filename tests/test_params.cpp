#include <atomic>
#include <cstdint>
#include <limits>
#include <string>
#include <thread>

#include "hlas/params.h"
#include "hlas/profile_json.h"
#include "hlas/triple_buffer.h"
#include "testing.h"

using namespace hlas;

namespace {
struct Packet {
  uint64_t seq = 0, v[6] = {};
  uint64_t sum = 0;
};
uint64_t checksum(const Packet& p) {
  uint64_t s = p.seq * 0x9E3779B97F4A7C15ull;
  for (auto x : p.v) s = s * 31 + x;
  return s;
}
}  // namespace

TEST(params_trivially_copyable_and_defaults) {
  static_assert(std::is_trivially_copyable_v<ChainParams>);
  ChainParams p;
  CHECK(p.denoise.spectralReductionDb == 12.0f);
  CHECK(p.effects.reverb.on == false && p.effects.pitch.on == false && p.effects.voiceFx.type == VoiceFxType::None);
  CHECK(p == ChainParams{});
}

TEST(triple_buffer_stress_coherent) {
  TripleBuffer<Packet> tb;
  constexpr uint64_t kWrites = 100000;
  std::atomic<bool> done{false};
  std::thread writer([&] {
    for (uint64_t i = 1; i <= kWrites; ++i) {
      Packet p; p.seq = i;
      for (int k = 0; k < 6; ++k) p.v[k] = i * (k + 1) + 7;
      p.sum = checksum(p);
      tb.write(p);
    }
    done = true;
  });
  uint64_t last = 0, bad = 0, reads = 0, backwards = 0;
  Packet got;
  for (;;) {
    const bool fin = done.load();
    if (tb.readLatest(got)) {
      ++reads;
      if (got.sum != checksum(got)) ++bad;
      if (got.seq < last) ++backwards;
      last = got.seq;
    }
    if (fin && last == kWrites) break;
    if (fin && !tb.readLatest(got)) break;  // nothing newer
  }
  writer.join();
  CHECK(bad == 0);
  CHECK(backwards == 0);
  CHECK(last == kWrites);
  CHECK(reads > 0);
}

TEST(triple_buffer_no_news_returns_false) {
  TripleBuffer<int> tb;
  int v = 0;
  CHECK(!tb.readLatest(v));
  tb.write(5); tb.write(6);
  CHECK(tb.readLatest(v) && v == 6);
  CHECK(!tb.readLatest(v));
}

TEST(profile_json_roundtrip_builtins) {
  const auto b = builtinProfiles();
  CHECK(b.size() == 3);
  CHECK(b[0].name == "Zpěv" && b[1].name == "Mluvení" && b[2].name == "Stream");
  for (auto pr : b) {
    pr.createdIso = "2026-12-07T10:00:00Z"; pr.micNote = "Test \"mic\"\n\t\\ ěšč";
    const std::string js = profileToJson(pr);
    Profile back;
    CHECK(profileFromJson(js, back));
    CHECK(back.name == pr.name && back.kind == pr.kind && back.createdIso == pr.createdIso && back.micNote == pr.micNote);
    CHECK(back.params == pr.params);
    CHECK(profileToJson(back) == js);
  }
  CHECK(b[0].params.effects.reverb.on && b[0].params.effects.reverb.type == ReverbType::Plate);
  CHECK(b[1].params.comp.ratio == 3.0f && !b[1].params.effects.reverb.on);
  CHECK(b[2].params.comp.ratio == 4.0f && b[2].params.saturation.on && b[2].params.output.targetLufs == -16.0f);
}

TEST(profile_json_unknown_missing_and_clamped) {
  Profile p;
  CHECK(profileFromJson(R"({"name":"X","bogus":[1,2,{"a":null}],"params":{"comp":{"ratio":99,"on":false},
        "eq":{"bands":[{"freq":5},{"q":0}]},"effects":{"autotune":{"key":40,"scale":9}},"denoise":{"spectralReductionDb":99}}})", p));
  CHECK(p.name == "X");
  CHECK(p.params.comp.ratio == 20.0f && !p.params.comp.on);
  CHECK(p.params.comp.thresholdDb == ChainParams{}.comp.thresholdDb);  // missing -> default
  CHECK(p.params.eq.bands[0].freq == 20.0f);
  CHECK_NEAR(p.params.eq.bands[1].q, 0.1, 1e-6);
  CHECK(p.params.effects.autotune.key == 11 && p.params.effects.autotune.scale == AutotuneScale::Minor);
  CHECK(p.params.denoise.spectralReductionDb == 30.0f);
  CHECK(profileFromJson("{}", p) && p.params == ChainParams{});
  CHECK(profileFromJson("  {\"name\":\"\\u010d\\ud83d\\ude00\"}  ", p) && p.name == "č\xF0\x9F\x98\x80");
}

TEST(profile_json_rejects_malformed) {
  const char* bad[] = {"", "{", "[1,2]", "{\"a\":}", "{\"a\":1,}", "{\"a\" 1}", "{'a':1}", "{\"a\":01}",
                       "{\"a\":\"unterminated}", "{\"a\":nul}", "{\"a\":1} trailing", "{\"a\":\"\\x\"}",
                       "{\"a\":1e999}", "{\"a\":\"\\ud800\"}", "{\"a\":NaN}", "\"just a string\""};
  for (const char* s : bad) {
    Profile p; p.name = "keep";
    CHECK(!profileFromJson(s, p));
    CHECK(p.name == "keep");  // untouched on failure
  }
  std::string deep(5000, '[');
  Profile p;
  CHECK(!profileFromJson(deep, p));
  std::string deepObj;
  for (int i = 0; i < 2000; ++i) deepObj += "{\"a\":";
  CHECK(!profileFromJson(deepObj, p));
  std::string junk(2000, '\xff');
  CHECK(!profileFromJson(junk, p));
}

TEST(clamp_params_ranges_and_nan) {
  ChainParams p;
  p.input.gainDb = 100; p.comp.ratio = 0.1f; p.denoise.spectralReductionDb = -5; p.gate.thresholdDb = std::numeric_limits<float>::quiet_NaN();
  p.effects.harmonizer.voices[1].interval = 99; p.effects.reverb.mix = 7;
  p.effects.voiceFx.type = static_cast<VoiceFxType>(77);
  clampParams(p);
  CHECK(p.input.gainDb == 24.0f && p.comp.ratio == 1.0f && p.denoise.spectralReductionDb == 0.0f);
  CHECK(p.gate.thresholdDb == -80.0f);
  p.output.gainDb = 6.0f; clampParams(p); CHECK(p.output.gainDb == 0.0f);
  CHECK(p.effects.harmonizer.voices[1].interval == 7 && p.effects.reverb.mix == 1.0f);
  CHECK(p.effects.voiceFx.type == VoiceFxType::Demon);
  ChainParams d;
  clampParams(d);
  CHECK(d == ChainParams{});  // defaults are inside every range
}

TEST(profile_json_floats_are_short_and_huge_values_safe) {
  Profile p; p.params.denoise.amount = 0.8f;
  const std::string js = profileToJson(p);
  CHECK(js.find("\"amount\": 0.8,") != std::string::npos || js.find("\"amount\": 0.8\n") != std::string::npos);
  Profile q;
  CHECK(profileFromJson("{\"params\":{\"input\":{\"gainDb\":1e300}}}", q));
  CHECK(q.params.input.gainDb == 24.0f);
}

TEST(profile_json_target_lufs_clamped) {
  Profile q;
  CHECK(profileFromJson("{\"params\":{\"output\":{\"targetLufs\":40}}}", q));
  CHECK(q.params.output.targetLufs == -6.0f);
  CHECK(profileFromJson("{\"params\":{\"output\":{\"targetLufs\":-99}}}", q));
  CHECK(q.params.output.targetLufs == -30.0f);
}
