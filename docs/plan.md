# Hlasivka v1 – implementation plan

Spec: `docs/spec.html` (product plan v2, Czech). Research behind it: `docs/research/01-04*.md`.
Where this plan and the spec disagree, the spec wins unless a ruling below says otherwise.

## Goal

A Windows desktop app (also builds on Linux for CI/testing) that takes a microphone, makes even a bad mic
sound as good as possible (denoise, EQ, de-ess, dynamics), adds effects and a soundboard, sends the result
to a virtual microphone (VB-CABLE "CABLE Input") and to headphones, calibrates itself in a guided test with the
user, and contains a Voice Coach (tuner + exercises). UI is Czech, premium, dark "studio" look.

## Global Constraints (binding for every task)

1. **Layout** (create exactly these roots):
   ```
   CMakeLists.txt            top level, options HLAS_BUILD_APP (ON), HLAS_BUILD_TESTS (ON)
   core/                     hlas_core static lib, PURE C++20, NO JUCE. include/hlas/*.h, src/*.cpp
   tests/                    hlas_tests executable (tiny in-house framework tests/testing.h), registered with ctest
   app/                      JUCE GUI app "Hlasivka" (app/src/*.cpp|h)
   ui/                       web UI: index.html, style.css, app.js, bridge.js (+ mock in bridge.js)
   third_party/              vendored: rnnoise (v0.1.1, BSD), libebur128 (MIT), signalsmith-stretch + signalsmith-linear (MIT)
   installer/                Inno Setup script
   .github/workflows/        windows.yml
   docs/                     spec, plan, research (exists)
   ```
2. **JUCE**: version 9.0.7 via `FetchContent` (`GIT_REPOSITORY https://github.com/juce-framework/JUCE.git`, `GIT_TAG 9.0.7`).
   Local builds here use `-DFETCHCONTENT_SOURCE_DIR_JUCE=/tmp/juce` (already cloned, 9.0.7). Never commit JUCE.
3. **Local build/test commands** (must stay green after every task):
   `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DFETCHCONTENT_SOURCE_DIR_JUCE=/tmp/juce && cmake --build build -j2 && ctest --test-dir build --output-on-failure`
   Linux deps (alsa, gtk3, webkit2gtk-4.1, curl) are installed. Use `-j2` (2 cores, 7 GB RAM).
4. **Real-time rules (core and engine)**: `process()` paths never allocate, lock, log or throw. All buffers sized in `prepare(sampleRate, maxBlock)`. Processing is **mono float** internally; the engine duplicates to stereo on output. Any block size 1..maxBlock must work.
5. **Sample rate**: the engine requests 48 kHz. Core blocks work at any rate, except RNNoise which only runs at 48 kHz (at other rates the denoiser bypasses itself and reports `active=false`).
6. **Block API convention** (all DSP blocks in core):
   `void prepare(double sampleRate, int maxBlock); void reset(); void process(float* data, int n);` (in place) plus plain setters. Blocks expose `int latencySamples() const` when non-zero.
7. **Parameters**: one plain struct `hlas::ChainParams` (Task 3) is the single source of truth for chain + effects settings; profiles are serialized ChainParams. UI→audio uses `hlas::TripleBuffer<ChainParams>` (Task 3). Meters audio→UI use `std::atomic<float>` fields.
8. **Language**: all user-facing strings in Czech (with diacritics). Code identifiers and comments in English.
9. **Licences**: no GPL code. Keep each vendored LICENSE file. The UI About screen lists RNNoise, libebur128, signalsmith, JUCE (Starter), VB-CABLE (donationware, vb-cable.com).
10. **Tests**: every core module gets tests on synthetic signals (sines, noise, bursts) asserting measurable behaviour (dB levels, frequencies, cents), not just "runs". Test framework: `tests/testing.h` with `TEST(name)` + `CHECK(cond)` + `CHECK_NEAR(a,b,tol)` macros, auto-registration, non-zero exit on failure.
11. **Design language (UI)**: dark plum ground `#140a18`/`#1d1022` surfaces, plum `#24122b`, lavender `#c9a6e0` signal colour, REC red `#ff4d3d` only for active/armed states, text `#f2ecf5`/muted `#b8a9c0`. Fonts: "Familjen Grotesk" headings, "Inter" body, both **bundled locally** in ui/fonts (no network at runtime; download woff2 from Google Fonts at build-prep time; if unreachable, fall back to system-ui and note it). No decorative diagonal stripes, no decorative circles/rings, no gradients-as-decoration, no emoji. 44 px min targets, visible focus, keyboard operable.
12. Commit after each task with message ending in:
    ```
    Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>
    Claude-Session: https://claude.ai/code/session_01FpwEF27b6GsNTDbDmjtixp
    ```
13. Scope rulings already made (do not re-open): no neural dereverb and no clap/RT60 step in v1; no AI voice conversion; no Whisper/ASR (speaking pace & fillers come later); no own kernel driver; autotune/pitch effects run on the broadcast path (monitor can switch to hearing the broadcast path).

---

## Task 1: Scaffold, build system, CI

**Model tier:** standard. **Files:** top-level `CMakeLists.txt`, `core/CMakeLists.txt`, `core/include/hlas/version.h`, `core/src/version.cpp`, `tests/CMakeLists.txt`, `tests/testing.h`, `tests/test_main.cpp`, `tests/test_smoke.cpp`, `app/CMakeLists.txt`, `app/src/Main.cpp`, `app/src/MainComponent.h/.cpp`, `ui/index.html`, `ui/bridge.js`, `.github/workflows/windows.yml`, `third_party/CMakeLists.txt`.

1. Top-level CMake (min 3.22, C++20). Options `HLAS_BUILD_APP` ON, `HLAS_BUILD_TESTS` ON. `add_subdirectory(third_party)`, `core`, `tests` (if option), `app` (if option; FetchContent JUCE only here).
2. `third_party/CMakeLists.txt` defines targets:
   - `hlas_rnnoise` static C lib from `third_party/rnnoise/src/*.c` (denoise.c, rnn.c, rnn_data.c, pitch.c, kiss_fft.c, celt_lpc.c; NOT rnn_reader.c unless needed), include `third_party/rnnoise/include`; suppress its warnings; define `_USE_MATH_DEFINES` on MSVC.
   - `hlas_ebur128` static C lib from `third_party/libebur128/ebur128/ebur128.c` (include dir ebur128, the queue dir if needed).
   - `hlas_signalsmith` INTERFACE target with include dirs `third_party/signalsmith-stretch/include` and `third_party/signalsmith-linear/include` (header-only; do NOT use their CMakeLists which FetchContent from network).
3. `core`: static lib `hlas_core` (initially version.cpp only: `const char* hlas::versionString()` returns "0.1.0"), links the three third_party targets PUBLIC/PRIVATE as appropriate.
4. `tests`: `hlas_tests` executable; `testing.h` per Global Constraint 10; smoke test for version string and that rnnoise `rnnoise_create(nullptr)`/`rnnoise_destroy` link and run, and ebur128_init works, and a signalsmith `Stretch<float>` can be constructed. `add_test(NAME hlas_tests COMMAND hlas_tests)`.
5. `app`: `juce_add_gui_app(Hlasivka PRODUCT_NAME "Hlasivka" COMPANY_NAME "Filip Odvody" NEEDS_WEBVIEW2 TRUE ...)`, modules juce_gui_extra, juce_audio_utils, juce_audio_devices, juce_audio_formats, juce_dsp. Compile defs `JUCE_WEB_BROWSER=1 JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1 JUCE_USE_CURL=0 JUCE_APPLICATION_NAME_STRING=... JUCE_ASIO=0` (ASIO SDK not vendored; WASAPI exclusive is our low-latency path on Windows). `juce_add_binary_data(HlasUi SOURCES <all files under ui/, glob>)`.
   The WebView2 static-linking option needs the WebView2 NuGet package on Windows: in CI install it with `nuget install Microsoft.Web.WebView2 -OutputDirectory %USERPROFILE%\AppData\Local\PackageManagement\NuGet\Packages` (JUCE looks there) — document the same in README. If it proves unworkable, use `JUCE_USE_WIN_WEBVIEW2=1` without static linking and note it.
6. `MainComponent`: a `juce::WebBrowserComponent` filling the window (1280×800, resizable, min 1000×680), options: `withNativeIntegrationEnabled()`, `withResourceProvider` serving BinaryData by path (mime by extension; `/` → index.html), Windows backend webview2 with user-data folder in app data `Hlasivka/WebView2`, Linux default. Native function `"hlas"` taking `(method:string, args:object)`; for now implements `ping` → returns `{ok:true, version}`. Window title "Hlasivka".
7. `ui/index.html` + `ui/bridge.js`: bridge exposes `window.hlas.call(method, args) → Promise` and `window.hlas.on(event, cb)`. Implementation uses JUCE's frontend protocol (see `juce_gui_extra/native/javascript/index.js` in /tmp/juce: copy that file into `ui/juce/index.js` and import it as an ES module; use its `getNativeFunction("hlas")` and `window.__JUCE__.backend.addEventListener`). When `window.__JUCE__` is absent (plain browser), bridge.js falls back to a **mock** object (stub: `ping` returns `{ok:true,version:"mock"}`) so UI can be developed in a browser. index.html shows "Hlasivka" and the ping result.
8. `.github/workflows/windows.yml`: on push/pull_request/workflow_dispatch, `windows-latest`: checkout, install WebView2 NuGet, configure with VS generator Release, build, run ctest, upload `Hlasivka.exe` (+ any needed files) as artifact `Hlasivka-windows`.
9. Verify: local build of core+tests+app (Linux) succeeds and ctest passes. You cannot run the GUI (no display); building it is the check.

## Task 2: Core DSP blocks

**Model tier:** standard. **Files:** `core/include/hlas/dsp/*.h`, `core/src/dsp/*.cpp`, `tests/test_dsp_*.cpp`.

Implement, each in its own header/source pair under namespace `hlas`, following Global Constraint 6:

- `Biquad` (RBJ cookbook: lowpass, highpass, bandpass, peaking, lowShelf, highShelf, notch; TDF-II; coefficient setters `setHighpass(f,q)` etc.; `magnitudeDb(freq)` helper for tests/UI curve).
- `Gate` (downward expander): threshold dB, range dB (max attenuation, e.g. -30), attack ms, hold ms, release ms, ratio (default 4 below threshold). Exposes `isOpen()` and `currentGainDb()`.
- `Compressor`: feed-forward, RMS-ish peak detector, threshold dB, ratio, soft knee dB, attack/release ms, makeup dB, `gainReductionDb()`.
- `Limiter`: look-ahead (default 2 ms) brickwall peak limiter, ceiling dBFS (default -1), release ms; reports latency; never exceeds ceiling on sample peaks (test with +12 dB sine bursts).
- `DeEsser`: split-band: band-pass/high-shelf detector around centre freq (default 5500 Hz), threshold dB, max reduction dB (default 8), applies dynamic attenuation ONLY to a high band (split via complementary crossover filters or a dynamic peaking/shelf filter). `reductionDb()`.
- `DePlosive`: detects bursts below ~150 Hz whose energy rises much faster/higher than the 300 Hz–3 kHz band; ducks only the low band for 20–60 ms; threshold param; plus fixed static HPF is NOT inside (HPF lives in EQ).
- `ParametricEq`: HPF (12 dB/oct, freq; 0 = off) + low shelf + 6 peaking bands + high shelf; each band {freq, gainDb, q, enabled}. `responseDb(freq)` for UI curve.
- `Saturation`: drive dB, mix 0..1, tanh with 2× oversampling (simple halfband or polyphase IIR) to limit aliasing; output level compensated.
- `Denoiser`: wraps RNNoise (`rnnoise_process_frame`, 480-sample frames at 48 kHz, scale ±32768). Internal input/output FIFOs so any block size works; latency 480 samples. `amount` 0..1 = wet/dry mix (dry delayed to align). `vadProbability()`. Inactive at non-48k (passes audio, `active()==false`).
- `LoudnessMeter`: wraps libebur128 mono, mode M|S|I|TRUE_PEAK; `momentaryLufs()`, `shortTermLufs()`, `integratedLufs()`, `truePeakDb()`, `reset()`. Allocation happens only in prepare. (ebur128_add_frames_float is fine on audio thread.)
- `Dsp utils` header: dbToGain, gainToDb, one-pole smoothing coefficient from ms, `Smoothed` param helper.

Tests (examples, all required): HPF at 100 Hz attenuates 30 Hz sine by ≥ 15 dB and passes 1 kHz within 0.5 dB; peaking +6 dB at 1 kHz measures +6±0.5 dB; gate attenuates -70 dBFS noise by ≥ 25 dB but passes -20 dBFS sine within 1 dB after attack; compressor at threshold -20, ratio 4, on 0 dBFS sine gives about -15 dBFS (±1.5); limiter output never > ceiling+0.01 dB; de-esser reduces a 6 kHz burst by ≥ 4 dB while 300 Hz sine changes < 0.5 dB; de-plosive reduces a 60 Hz 30 ms burst ≥ 6 dB while a 1 kHz sine is unchanged; denoiser reduces white noise at -40 dBFS by ≥ 10 dB at amount 1 (RNNoise on pure noise) and preserves a voiced-like harmonic signal's level within 6 dB (document if RNNoise suppresses synthetic tones; then use a pulse-train with formant-like filtering); loudness meter reads a 1 kHz sine at -20 dBFS as ≈ -23 LUFS momentary (mono: within ±1 LU of the expected value computed per BS.1770 for mono; compute expected in the test comment); saturation at drive 0 dB, mix 0 is transparent; all blocks process a block size of 1 and of 1024 identically to a reference within tolerance.

## Task 3: Voice chain, params, triple buffer, profiles

**Model tier:** standard. **Files:** `core/include/hlas/params.h`, `core/include/hlas/triple_buffer.h`, `core/include/hlas/voice_chain.h`, `core/src/voice_chain.cpp`, `core/include/hlas/profile_json.h`, `core/src/profile_json.cpp`, `tests/test_chain.cpp`, `tests/test_params.cpp`.

1. `params.h`: `struct ChainParams` with nested structs (all floats/bools/ints, defaults = a sane "Mluvení" voice):
   `input {gainDb}`, `gate {on, thresholdDb, rangeDb, attackMs, holdMs, releaseMs}`, `denoise {on, amount}`, `deplosive {on, thresholdDb}`, `eq {on, hpfHz, lowShelf{freq,gainDb}, bands[6]{on,freq,gainDb,q}, highShelf{freq,gainDb}}`, `deesser {on, freqHz, thresholdDb, maxReductionDb}`, `comp {on, thresholdDb, ratio, kneeDb, attackMs, releaseMs, makeupDb}`, `saturation {on, driveDb, mix}`, `effects {...}` (Task 4 fills: pitch, autotune, harmonizer, reverb, voiceFx; define the struct here with all fields and defaults OFF so Task 4 only implements), `limiter {on, ceilingDb, releaseMs}`, `output {gainDb}`, `macro {shape 0..1, intensity 0..1}` (informational; calibration uses them), `kind` enum `ProfileKind {Singing, Speaking, Stream}`, `name` std::string (fixed-size char array is NOT required; the TripleBuffer copies on the UI thread only).
   Effects struct fields: `pitch {on, semitones, formantSemitones, preserveFormant}`, `autotune {on, key 0-11, scale (Chromatic/Major/Minor), retuneMs, amount 0..1, humanize 0..1}`, `harmonizer {on, voices[2]{on, interval (scale steps, -7..7), gainDb}}`, `reverb {on, type (Room/Hall/Plate), sizeS decay seconds, damping 0..1, preDelayMs, mix 0..1}`, `voiceFx {type enum None/Robot/Radio/Telephone/Megaphone/Bitcrush/Demon, amount 0..1}`.
2. `triple_buffer.h`: lock-free single-producer/single-consumer triple buffer template (`write(const T&)` on UI thread, `bool readLatest(T&)` on audio thread — readLatest must not allocate: it swaps indices, and the caller copies into a preallocated T; since ChainParams has a std::string name, the AUDIO side must never copy `name` — solve by keeping `name` out of ChainParams: put it in a separate `Profile {std::string name; ProfileKind kind; ChainParams params; std::string createdIso; std::string micNote;}` and keep ChainParams trivially copyable; static_assert(std::is_trivially_copyable_v<ChainParams>)).
   → Ruling: ChainParams is trivially copyable; `name` lives in `Profile`.
3. `VoiceChain` (broadcast path): order input gain → gate → denoise → deplosive → EQ → deesser → comp → saturation → effects (Task 4 inserts its EffectsRack here; for now a pass-through hook `EffectsRack* effects` nullable or a member with process no-op) → limiter → output gain. `setParams(const ChainParams&)` (called at block start on the audio thread; must be cheap and allocation-free; recompute coefficients only when values changed). Meters struct `ChainMeters` with atomics: inputPeakDb, inputRmsDb, gateOpen, gateGainDb, denoiseVad, deesserReductionDb, compGainReductionDb, limiterReductionDb, outputPeakDb, outputMomentaryLufs, outputShortTermLufs. `latencySamples()` = sum of blocks. A `bypassAll` flag (A/B) that outputs the input delayed by the chain latency (so A/B switch has no time jump) and level-matched? No: plain bypass, but still delay-compensated.
4. `MonitorChain` (low latency path): input gain → gate → EQ → comp → limiter with the SAME params (shares ChainParams), no denoiser/deplosive/effects. Latency only from limiter lookahead (allow limiter lookahead 0.5 ms in monitor chain).
5. `profile_json`: serialize/deserialize `Profile` to/from JSON text WITHOUT external libs (write a small, strict JSON writer + a minimal recursive-descent parser sufficient for objects/arrays/numbers/strings/bools/null, with escape handling) — or vendor nothing and keep it ~250 lines. Unknown keys ignored, missing keys keep defaults, out-of-range values clamped to documented ranges (write a `clampParams(ChainParams&)` used by both JSON load and calibration). Builtin factory profiles function `builtinProfiles()` → Zpěv, Mluvení, Stream (sensible params: Zpěv: gentle comp 2.5:1, plate reverb on mix 0.15, denoise amount 0.5; Mluvení: comp 3:1, denoise 0.8, deesser on, no reverb; Stream: comp 4:1, saturation light, denoise 0.9, loudness target -16).
6. Tests: triple buffer stress (two threads, 100k writes, reader always sees a coherent value — embed a checksum field); JSON round-trip equality for builtin profiles; parser rejects malformed input safely (returns false/optional, no crash) on 10 malformed samples; clamping; chain processes 10 s of noise+sine without NaN/inf with all blocks on, block sizes 1/64/480/1024 random; bypassAll output equals delayed input; monitor chain latency ≤ 48 samples at 48 kHz.

## Task 4: Effects rack and pitch detection

**Model tier:** standard. **Files:** `core/include/hlas/analysis/pitch_detector.h`, `core/src/analysis/pitch_detector.cpp`, `core/include/hlas/fx/*.h`, `core/src/fx/*.cpp`, `tests/test_pitch.cpp`, `tests/test_fx.cpp`; modify `voice_chain` to own and call `EffectsRack`.

1. `PitchDetector`: McLeod Pitch Method (NSDF + peak picking, parabolic interpolation, clarity threshold 0.9 default), frame 2048 @48k with hop 256 (configurable), range 60–1200 Hz. Streaming API `push(const float*, n)`; `latest()` → `{hz, clarity, valid}`; also offline `track(const float* x, size_t n, double sr) → std::vector<PitchFrame{timeS, hz, clarity}>`. No allocation in push (preallocated ring + scratch; FFT-based autocorrelation optional — direct O(N·W) is acceptable only if under ~5% CPU at hop 256; prefer FFT via signalsmith-linear's FFT or a small own radix-2).
2. Music helpers `hlas/analysis/music.h`: hzToMidi, midiToHz, cents between, nearestScaleNote(midi, key, scale), noteName (Czech-friendly but standard "A4", "C#3"; use English letters, sharps).
3. `PitchShifter` (signalsmith-stretch, `presetCheaper`, mono): semitones, formant semitones / preserve formant (use `setFormantFactor`/`setFormantBase` as the library provides), latency reported. Fixed-ratio pitch shift with equal in/out lengths per block.
4. `Autotune`: PitchDetector (hop 128, frame 1024 for responsiveness) → target note by key/scale (with hysteresis ±35 cents to avoid flicker) → correction semitones smoothed by retuneMs (0 = instant) and amount → PitchShifter transpose with formant preservation. Exposes current detected midi/cents for UI. Bypass when no voiced pitch (clarity low) by gliding correction to 0.
5. `Harmonizer`: up to 2 voices, each a PitchShifter whose transpose = scale-aware interval from the detected note (reuse the autotune's detector output if both on, else own detector), gainDb; mixed with dry.
6. `Reverb`: 8-line FDN (Householder or Hadamard mixing), prime-ish delay lengths scaled by type (Room/Hall/Plate), per-line damping lowpass, decay from sizeS (RT60 → feedback gains), pre-delay, input HPF 200 Hz and output high-cut 8 kHz for vocal-friendly tails, mix. Mono in, mono out (sum two decorrelated taps).
7. `VoiceFx`: Robot (ring mod 50–150 Hz + slight comb), Radio (band-pass 400–3500 + saturation + light noise), Telephone (band-pass 300–3400, harder), Megaphone (band-pass 600–4000 + heavy drive + slight resonance), Bitcrush (bit depth + sample-rate reduction by amount), Demon (PitchShifter -7 semitones, formant -4, + low shelf + drive). `amount` = wet mix.
8. `EffectsRack` order: autotune → pitch → harmonizer → voiceFx → reverb; each only when on. Integrate into `VoiceChain` before limiter; update chain latency.
9. Tests: detector within ±10 cents on sines 82–880 Hz and on a sawtooth 110 Hz (harmonic-rich), returns invalid on white noise; `track()` on a glide 100→400 Hz is monotonic; pitch shifter +12 semitones on a 220 Hz sine yields 440±5 Hz (measure with the detector after latency); autotune with key C major on a 450 Hz sine (A4 + ~31 cents) with retune 0 outputs 440±5 Hz; reverb impulse response decays by ≥ 50 dB within (sizeS × 1.5) s and is NaN-free; voice fx each produce finite output and Radio attenuates 100 Hz by ≥ 12 dB.

## Task 5: Calibration ("Asistent")

**Model tier:** most capable (judgment-heavy DSP decisions). **Files:** `core/include/hlas/analysis/spectrum.h`, `core/src/analysis/spectrum.cpp`, `core/include/hlas/calibration.h`, `core/src/calibration.cpp`, `tests/test_calibration.cpp`.

Spec reference: `docs/spec.html` section "Asistent" and `docs/research/03-dsp-ai.md` §11 and §13. Steps for v1 (no clap step):
`Level` (3 s normal speech), `Silence` (5 s), `Reading` (≈20 s Czech passage), `Sibilance` (sentence full of s/š/c/č), `Plosives` ("pa ta ka" ×5), `Range` (Singing only: glide lowest→highest), then `Verify` computed internally (no recording).

1. `ThirdOctaveAnalyzer`: long-term average spectrum in 1/3-octave bands 50 Hz–16 kHz from frames (FFT 4096, Hann, hop 1024), optional frame gating by a predicate (active speech only: frame RMS > noise floor + 10 dB).
2. Target curves (third-octave dB offsets, relative, normalized at 1 kHz) for `Natural` (LTASS-like: broad max 250–500 Hz, flat 2–6.3 kHz, falling above 10 kHz), `Broadcast` (a little less 200–400, +2 dB 2–4 kHz presence), `PopVocal` (brighter: +3 dB 8–12 kHz air, less low-mid). Document numbers in code.
3. `Calibrator`:
   - `begin(double sr, ProfileKind kind, const ChainParams& base)`
   - `addAudio(Step, const float*, size_t)` accumulates raw input (allocation allowed – NOT on audio thread; the engine copies recorded audio here from a FIFO on a worker/message thread).
   - `StepReport finishStep(Step)` → `{bool ok; std::string messageCs; std::map<std::string,float> metrics;}` with sanity checks and Czech retry hints: Level: clipping (> -0.5 dBFS) → "Ztlum mikrofon…", too quiet (speech peaks < -30 dBFS) → "Přidej gain nebo se přibliž…"; Silence: if speech detected (VAD-ish energy variance) → retry; Reading: too short active speech < 8 s → retry; Range: < 5 semitones of confident pitch → retry.
   - `CalibrationResult compute()` → `{ChainParams params; std::vector<std::string> explanationCs; Measurements m;}`:
     - input gain so speech peaks (95th pct of frame peaks in Level+Reading) land at −12 dBFS (clamp ±24 dB);
     - gate threshold = noise floor (10th pct frame RMS from Silence) + 8 dB (clamped -80..-30), range -25 dB;
     - denoise amount from SNR (speech RMS median − noise floor): SNR ≥ 45 dB → 0.3, ≤ 20 dB → 1.0, linear between; on;
     - EQ: measure LTAS of Reading active frames, difference to target curve (kind→curve: Speaking→Broadcast, Stream→Broadcast, Singing→PopVocal), smooth across bands, fit into HPF + low shelf + 6 peaking bands + high shelf, each clamped ±6 dB, total boost cap +8 dB; scale by `macro.shape` (default 0.7); HPF from lowest stable energy (Speaking 90–120 Hz, Singing from Range low note: 0.7 × lowest f0, clamped 50–120);
     - mud cut: if 200–400 Hz excess > 3 dB → a peaking cut there (part of the fit);
     - de-esser: centre = median spectral peak 3–10 kHz of high-HF/LF-ratio frames in Sibilance; threshold from those frames' band level − 6 dB × intensity;
     - de-plosive threshold from Plosives sub-150 Hz peaks vs voiced average;
     - compressor: threshold near median short-term level of Reading after gain, ratio 2–4 from loudness range (10–90 pct), attack 10 ms, release 120 ms, makeup to reach target loudness (Speaking/Stream −16 LUFS, Singing −18 LUFS) — scale ratio by `macro.intensity`;
     - limiter ceiling −1 dBFS;
     - Verify: run the computed chain offline (VoiceChain, 48 kHz) on the Reading audio, measure integrated LUFS and residual noise in Silence audio; if loudness off target by > 1.5 LU, adjust makeup once (bounded ±6 dB); record verified numbers.
     - explanationCs: 4–7 short Czech sentences with real numbers, e.g. "Šum v místnosti −52 dB. Gate jsem nastavil na −44 dB a odšumění na 40 %.", "Kolem 180 Hz máš navíc 3 dB, ubral jsem je.", "Sykavky máš kolem 5,2 kHz, tam pracuje de-esser.", "Výsledná hlasitost −16 LUFS, špička −1 dB." (decimal comma, Unicode minus).
   - Every derived param clamped with `clampParams`.
   - Range step (Singing): store low/high midi (5th/95th pct of confident f0); autotune key unchanged; set harmonizer/pitch nothing.
4. Tests with synthetic data: noise floor detection (-60 dBFS noise → gate ≈ -52±2); gain target (speech-like signal peaking at -24 → gain ≈ +12±1); a reading signal with +6 dB boost at 200 Hz produces an EQ cut near 160–315 Hz of at least -3 dB; a sibilance signal with bursts centred at 5 kHz → de-esser freq 5 kHz ±15%; SNR mapping; retry messages on clipped/quiet/too-short inputs; explanation non-empty Czech; all params within clamps; compute() deterministic.
   For "speech-like" test signals build: pulse train (f0 110–140 Hz with slow vibrato) → formant filters (500/1500/2500 Hz) → syllabic amplitude envelope 4 Hz with pauses → plus noise floor. Put this generator in `tests/signals.h` (reusable by Task 6).

## Task 6: Voice Coach core

**Model tier:** standard. **Files:** `core/include/hlas/coach.h`, `core/src/coach.cpp`, `tests/test_coach.cpp`.

Spec: `docs/spec.html` "Voice Coach" + `docs/research/04-voice-coach.md` §3, §5. v1 exercises (implement scoring for these; UI in Task 8):
- `S1 warmup` (gate only: continuous voicing, no breaks ≥ 300 ms, ≥ 60 s total voiced → pass),
- `S2 range` (low/high comfortable notes: 5th/95th pct of confident f0 with clarity ≥ 0.9, crack count = octave jumps),
- `S3 pitch match` (target midi; judge steady part: skip first 150 ms; mean signed cents, SD cents; tier great ≤20, good ≤35, ok ≤50 on |mean| ; score 0–100 = max(0, 100 − 1.6·|mean| − 0.6·SD)),
- `S6 sustain` (SD cents, drift cents/s via linear regression, duration, vibrato rate Hz + extent cents via 3–9 Hz analysis of the cents contour),
- `S7 MPT` (longest continuous voiced run in seconds, gaps < 150 ms bridged),
- `T1 speaking pitch` (median Hz, SD in semitones, range 5–95 pct in semitones) and `T5 expressiveness` (same stats compared to the user's stored baseline: ratio),
- generic `takeCompare(trackA, trackB)` (per-note cents deviation vs a reference melody given as [(startS, endS, midi)] → per-note mean cents + percent within 50 c).
Also `SessionRecord` struct + JSON (reuse Task 3 JSON utilities) and `PersonalBests` update logic (best = higher score / lower SD / longer MPT / wider range), with `weekSessions` count. Pure functions over `std::vector<PitchFrame>` + optional RMS vector.
Tests: synthetic tracks (exact sines via PitchDetector, and directly constructed PitchFrame vectors) for each exercise with expected numbers within tolerance; vibrato 5.5 Hz ±0.3, extent 60 c ±10 detected; MPT with a 100 ms gap bridged and a 400 ms gap not; best-update logic.

## Task 7: Audio engine, storage, bridge (JUCE)

**Model tier:** most capable. **Files:** `app/src/AudioEngine.h/.cpp`, `app/src/SecondaryOutput.h/.cpp`, `app/src/Soundboard.h/.cpp`, `app/src/Recorder.h/.cpp`, `app/src/Storage.h/.cpp`, `app/src/Bridge.h/.cpp`, modify `MainComponent`, `app/CMakeLists.txt`.

1. `AudioEngine` (juce::AudioIODeviceCallback): main device via `juce::AudioDeviceManager` (input = microphone, output = headphones). Request 48 kHz and the smallest buffer the device offers (show actual). Device type priority on Windows: "Windows Audio (Exclusive Mode)" if user enables low-latency mode, else "Windows Audio" (shared). Settings choose input device, input channel (mono pick, or L+R average), monitor output device, broadcast output device (default: name containing "CABLE Input" if present).
   Per callback: copy chosen input channel(s) → mono buffer → raw tap (Recorder FIFO, PitchDetector for tuner) → `MonitorChain` → monitor out (if monitor enabled, with monitor volume; source switch Direct/Broadcast: "Přímý (nízká latence)" vs "Jak tě slyší ostatní" — the latter routes the broadcast-chain output into monitor) ; `VoiceChain` (broadcast) + soundboard mix + ducking → push to `SecondaryOutput` FIFO.
   Params: `TripleBuffer<ChainParams>` read at block start. Mute (broadcast) and push-to-talk state atomics.
2. `SecondaryOutput`: opens a separate `juce::AudioIODevice` (WASAPI shared) for the broadcast device with its own callback; SPSC float FIFO (≥ 200 ms); drift compensation by adaptive resampling (`juce::LagrangeInterpolator` / `juce::WindowedSincInterpolator`, ratio adjusted by a slow PI loop on FIFO fill toward a 2-block target, ±0.5% max); on underrun outputs silence and counts it; reports its latency. If the broadcast device equals the main output device, skip it and mix into main output.
3. Latency report: input latency + output latency + buffer sizes from JUCE device + chain latencies → `monitorLatencyMs`, `broadcastLatencyMs`.
4. `Soundboard`: up to 24 pads {id, name, file path (copied into app data sounds/), gainDb, destinations {broadcast, monitor}, loop, trim start/end s, hotkey string, colour index}. Load with `juce::AudioFormatManager` (wav, mp3, flac, ogg) on a background thread, resample to 48 kHz, store as float buffers; audio thread plays voices (max 8 concurrent) without allocation; ducking: when any pad plays to broadcast, voice gain ducks by `duckDb` (default -8 dB) with 50 ms attack / 300 ms release. Stop all.
5. `Recorder`: lock-free raw-input FIFO drained by a background thread into (a) calibration step buffers, (b) coach capture buffers, (c) Instant Replay ring of the last 30 s of the BROADCAST output (separate FIFO) → `saveReplay()` writes WAV 48 kHz 24-bit into app data `replays/Hlasivka-YYYY-MM-DD-HHMMSS.wav`.
6. `Storage`: app data dir (`userApplicationDataDirectory/Hlasivka`): `settings.json` (devices, monitor, low-latency mode, hotkeys, current profile id, ducking, first-run flag), `profiles/*.json` (Profile via core JSON), `coach/history.json`, `sounds/`, `replays/`. Atomic writes (write temp + rename). Load builtin profiles on first run.
7. `Bridge`: implements the native function `hlas(method, args)` dispatcher and events. Methods (args/returns are JSON objects; define and document them in `app/src/Bridge.h` as a comment table — this is the contract Task 8 consumes):
   `ping`, `getState` (devices list, selected, profile list, current profile (full Profile), meters snapshot, latency, soundboard pads, settings, vbcableDetected), `setDevices`, `setMonitor {enabled, volumeDb, source}`, `setLowLatency`, `setParams {params}` (full ChainParams JSON), `setBypass {on}`, `setMute`, `profiles.list/load/save/saveAs/delete/rename/exportPath/import`, `calib.begin {kind}`, `calib.startStep {step}` (starts recording raw input), `calib.stopStep` → StepReport, `calib.compute` → {profile params, explanation[], metrics}, `calib.apply {name}` (saves profile & activates), `calib.cancel`, `coach.start {exercise, targetMidi?}`, `coach.stop` → scored result + updates history/bests, `coach.history`, `coach.setBaseline`, `pads.add {filePath}` (file chosen through a native `juce::FileChooser` opened by method `pads.pickFile`), `pads.update`, `pads.remove`, `pads.play {id}`, `pads.stopAll`, `replay.save` → path, `openFolder {which}`, `about`.
   Events (emit from a 30 Hz juce::Timer on the message thread, never from audio thread): `meters` (ChainMeters + monitor/broadcast peaks + secondary underruns + cpu %), `pitch` (hz, midi, cents, clarity — 30 Hz), `calib.level` (live input level during steps), `state` (after changes), `toast {kind, textCs}` for errors (device failed, file load failed).
8. Robustness: device open failures produce Czech toasts and keep the app running; if the broadcast device disappears, retry every 3 s; on first run pick sensible defaults (default input, default output for monitor (monitor OFF by default to avoid feedback with speakers), CABLE Input for broadcast if present).
9. Verification here: build passes on Linux; add a headless test target `hlas_engine_tests` (only if feasible without a display) OR an `--selftest` command-line mode of the app that runs the engine against a `juce::AudioIODevice`-less offline render of a test WAV through VoiceChain + Soundboard and exits 0; run it under `xvfb-run` if available (install xvfb via apt if needed). At minimum, unit-test Storage round-trip and Soundboard mixing/ducking offline (they don't need devices) in the selftest.

## Task 8: Web UI (premium)

**Model tier:** most capable. **Files:** `ui/index.html`, `ui/style.css`, `ui/app.js`, `ui/views/*.js` (ES modules), `ui/bridge.js` (extend mock to the FULL Task 7 contract with realistic fake meters/pitch so the UI is fully clickable in a browser), `ui/fonts/*`.

Screens (left sidebar navigation with icons drawn as inline SVG, Czech labels): **Studio**, **Asistent**, **Efekty**, **Soundboard**, **Coach**, **Nastavení**. Top bar: profile picker (Zpěv/Mluvení/Stream/custom), A/B toggle ("Původní / Hlasivka"), Mute, live input+output meters, latency badge ("Odposlech 9 ms · Vysílání 31 ms"), REC-red dot when broadcasting. Mini mode toggle (compact 360×140 layout: profile, mute, level, A/B).

- **Studio**: the chain as a horizontal/wrapping row of cards in signal order (Vstup, Gate, Odšumění, De-plosive, EQ, De-esser, Kompresor, Saturace, Efekty, Limiter, Výstup). Each card: name, on/off switch, ONE big main control (custom-drawn knob or slider, drag + wheel + keyboard arrows, double-click resets), a tiny live meter relevant to the block (gate LED, GR meter, de-esser reduction, LUFS), and an expand ("Detail") panel with all parameters. EQ card detail shows an interactive EQ curve (canvas; drag band handles; HPF handle) using the same biquad math as core (port the RBJ formulas to JS). Big hero element: **live "otisk hlasu"** – a scrolling spectrogram (canvas) of the output, lavender-on-plum palette, with the REC red reserved for clipping. Macro knobs Shape + Intensity at the top of Studio.
  The UI keeps the full ChainParams client-side and sends `setParams` debounced (~30 ms) on change.
- **Asistent**: full-screen wizard. Intro (what will happen, ~3 min, use your normal mic position; choose profile kind Zpěv/Mluvení/Stream). Each step: big instruction, the Czech text to read (phonetically rich passage ~20 s; sibilance sentence; "pa ta ka"), live input level, record button (REC red) with countdown and progress ring replaced by a progress BAR (no rings), step report (ok / retry with hint). Final screen: explanation sentences, before/after: A/B toggle to listen live, "Uložit jako profil" with name field, "Zkusit znovu". Write the Czech reading passage yourself (natural, ~60 words, contains all common Czech sounds incl. ř, sibilants, plosives).
- **Efekty**: autotune (key/scale pickers, retune speed knob, amount, live note + cents display), pitch & formant, harmonizer (2 voices), reverb (type, size, damping, pre-delay, mix), voice FX grid (cards for Robot, Rádio, Telefon, Megafon, Bitcrush, Démon with amount) — each audible instantly.
- **Soundboard**: grid of pads (add via file picker, drag to reorder), each pad: name, colour, play state progress, destinations toggles (Do mikrofonu / Do sluchátek), gain, loop, hotkey assignment field ("Stiskni klávesu…"), remove. "Zastavit vše". Ducking amount slider. Instant Replay button "Uložit posledních 30 s".
- **Coach**: (a) live **tuner**: large note name, cents needle as a horizontal bar, pitch trace (canvas) over a piano-roll grid for the last 10 s; (b) exercise list (S1 Rozezpívání, S2 Rozsah, S3 Trefa tónu, S6 Držený tón, S7 Výdrž, T1 Výška řeči, T5 Živá intonace) each with goal, instructions, start/stop, result screen showing raw metrics first then score, and a "Jak se to počítá?" popover; (c) pre-session check-in (svěží / OK / unavený / bolí → if bolí, range test disabled with gentle text); (d) personal bests and simple trend sparkline per metric (SVG), weekly sessions count (target 3/týden), no streaks/badges; (e) safety note: "Vzdělávací nástroj, ne zdravotnický prostředek." and the 2-weeks hoarseness advice.
- **Nastavení**: devices (input + channel, monitor output, broadcast output with VB-CABLE detection: if missing, a clear Czech guide + link vb-cable.com, and "Jak nastavit Discord" steps: Vstupní zařízení = CABLE Output), low-latency mode toggle with explanation, monitor source, hotkeys list, autostart & tray toggles (Task 9 wires them; show disabled with "brzy" if methods absent), data folder buttons, About (licences per Global Constraint 9).

Quality bar: looks like a shipped premium product (think Wave Link 3 / modern DAW), consistent 8 px spacing grid, subtle 1 px borders, no layout shift, 60 fps canvases via requestAnimationFrame, all controls keyboard-accessible with visible focus, tooltips in Czech, empty states written properly, toasts for errors. Works in the 1000×680 minimum window. No external network requests (fonts local).
Verification: open `ui/index.html` with the mock bridge in headless Chromium (Playwright if installable via pip/npm; else use node + puppeteer) and take screenshots of every screen at 1280×800 and 1000×680; inspect them (Read the PNGs) and fix visual defects; ensure zero console errors. Put screenshots in `docs/screenshots/` (commit them; they're also for the README).

## Task 9: Windows integration, installer, README

**Model tier:** standard. **Files:** `app/src/WinIntegration.h/.cpp`, `app/src/Tray.h/.cpp`, modify Bridge/MainComponent/settings, `installer/hlasivka.iss`, `README.md`, `.github/workflows/windows.yml`.

1. Global hotkeys (Windows only, `#if JUCE_WINDOWS`): hidden message-only window + `RegisterHotKey`; bindings from settings for: mute toggle, profile next, A/B toggle, replay save, stop all sounds, each pad. Push-to-talk (hold) via `SetWindowsHookEx(WH_KEYBOARD_LL)` only when enabled; documented anti-cheat caveat. Non-Windows: methods return `{supported:false}`.
2. Tray: `juce::SystemTrayIconComponent` with menu (Otevřít, Ztlumit, profiles submenu, Ukončit); closing the window hides to tray when enabled (default on, setting).
3. Autostart: HKCU `Software\Microsoft\Windows\CurrentVersion\Run` value "Hlasivka" = `"<exe>" --minimized` via `juce::WindowsRegistry`; `--minimized` starts hidden in tray.
4. Bridge methods: `hotkeys.get/set`, `system.setAutostart`, `system.setTray`, `system.checkAudioEnhancements` (best-effort: just return guidance text; don't touch registry), `system.repairAudio` (re-open devices, re-detect CABLE, report).
5. Installer: Inno Setup script installing to `{autopf}\Hlasivka`, Start menu + optional desktop shortcut, optional autostart task, and an optional component "VB-CABLE" that runs the official VB-CABLE setup if the user placed it in `installer\vbcable\` (we don't redistribute binaries in git); shows the VB-Audio attribution "VB-CABLE je donationware od VB-Audio (vb-cable.com)" per their licence.
6. README.md in Czech: what it is, screenshots (from docs/screenshots), quick start (download from GitHub Actions artifact or build), build steps (VS 2022 + CMake + WebView2 NuGet), Discord/OBS setup, troubleshooting (crackling → 48 kHz everywhere, disable Windows enhancements; latency; no sound in Discord → app must run), licences, roadmap of what's not in v1 (dereverb, AI voice, Whisper coach, own driver).
7. CI: ensure workflow builds Release, runs tests, uploads the exe artifact, and also compiles the installer with Inno Setup (`choco install innosetup`) uploading `Hlasivka-Setup.exe`.
