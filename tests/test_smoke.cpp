#include <cstring>
#include <ebur128.h>
#include <rnnoise.h>
#include <signalsmith-stretch/signalsmith-stretch.h>

#include "hlas/version.h"
#include "testing.h"

TEST(version_string) { CHECK(std::strcmp(hlas::versionString(), "0.4.10") == 0); }

TEST(rnnoise_links_and_runs) {
  DenoiseState* st = rnnoise_create(nullptr);
  CHECK(st != nullptr);
  float frame[480] = {};
  const float vad = rnnoise_process_frame(st, frame, frame);
  CHECK(vad >= 0.0f && vad <= 1.0f);
  rnnoise_destroy(st);
}

TEST(ebur128_init) {
  ebur128_state* st = ebur128_init(1, 48000, EBUR128_MODE_I);
  CHECK(st != nullptr);
  ebur128_destroy(&st);
}

TEST(signalsmith_stretch_constructs) {
  signalsmith::stretch::SignalsmithStretch<float> s;
  s.presetDefault(1, 48000.f);
  CHECK(s.inputLatency() > 0);
}
