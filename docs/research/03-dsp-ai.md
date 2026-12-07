# Hlasivka: DSP and AI building blocks (research, 2026-12-07)

Scope: real-time Windows voice app in C++ (JUCE) or Rust. Sources are linked inline. Pages were fetched through a cache, so version and star counts may lag.

Legend: **[FACT]** read in a fetched source. **[KNOWLEDGE]** from my own background and not re-verified here; check before relying on it.

---

## 0. Cross-cutting flags

| Item | Why it matters |
|---|---|
| **JUCE itself** | JUCE 8 is dual-licensed AGPLv3 or the JUCE commercial licence. A closed-source app must use a JUCE licence; tier is set by revenue/funding ([JUCE forum](https://forum.juce.com/t/do-i-need-the-starter-or-indie-licence/69021)). A personal, open-source app can use AGPLv3. Rust avoids this question. |
| **Rubber Band** | GPL v2+, or a paid commercial licence with no royalties ([licence page](https://breakfastquay.com/rubberband/license.html)). GPL applies if you ship it in a closed app. |
| **NVIDIA Maxine** | The evaluation licence forbids production use and redistribution ([licence PDF](https://developer.download.nvidia.com/maxine/nvidia-maxine-evaluation-license-2024.12.06.pdf)). Not usable for a shipped app without a separate agreement. |
| **FCPE / Seed-VC / LLVC / DPDFNet code** | Papers are CC-BY-NC-SA or otherwise unclear; code licences were not confirmed. Check each repo's LICENSE file. |
| **Beatrice JVS** | w-okada's page says it is not MIT-licensed ([README](https://www.github.com/w-okada/voice-changer/blob/master/README_en.md)). |
| **Zita-AT1, Autotalent, MXTune** | [KNOWLEDGE] Zita-AT1 and Autotalent are GPL. MXTune is GPL3 per [Ardour thread](https://discourse.ardour.org/t/open-source-pitch-correction-with-formant-shift/111619). Treat them as algorithm references, not code to link. |

---

## 1. Noise suppression

### 1.1 DeepFilterNet (DFN2/DFN3), recommended primary
- **License:** MIT or Apache-2.0, at your option ([repo](https://github.com/rikorose/deepfilternet)).
- **Latency/CPU:** the original paper reports 40 ms overall latency (20 ms window, 10 ms hop, 2 frames lookahead) and a single-thread real-time factor of 0.19 on a laptop i5-8250U ([paper](https://arxiv.org/pdf/2305.08227)). Version-specific numbers (DFN3) were not on that page.
- **Languages:** the runtime is Rust (`libDF` crate), with a LADSPA plugin and a CLI. The CLI takes 48 kHz only.
- **ONNX route:** a community ONNX export of DFN3 (MIT) exposes `feat_erb`/`feat_spec` inputs and mask/coefficient outputs. It needs you to re-implement the STFT, ERB features and deep-filter step yourself ([HF export](https://huggingface.co/aufklarer/DeepFilterNet3-ONNX/blob/main/README.md)). Frame is 960-point FFT, 480 hop, 48 kHz.
- **Maturity:** about 4.8k stars, 1,600 commits. The upstream release page is empty, so activity looks slower than in 2023. For Rust it is the lowest-friction option, since the real runtime is already Rust.
- **Fit:** best quality-per-CPU among open options. Speech-focused, so singing may get artifacts. Offer a bypass/"gentle" mix control.

### 1.2 RNNoise and forks, recommended fallback
- **License:** BSD-3-Clause ([xiph/rnnoise](https://github.com/xiph/rnnoise)). 48 kHz, tiny model. The model format changed after v0.1.1, and a smaller "little" model is offered.
- **Cost:** very low. The README advises AVX2 builds. Latency is about 10 ms frame + lookahead [KNOWLEDGE].
- **Rust:** `nnnoiseless` is a Rust port with a C API and replaceable weights ([docs.rs](https://docs.rs/crate/nnnoiseless/latest/source/README.md)). It is also used by Mumble's fork [ReNameNoise](https://github.com/mumble-voip/ReNameNoise). Licence of nnnoiseless was not shown on the page; the port derives from BSD code [KNOWLEDGE], so check COPYING.
- **Quality:** reduces stationary and moderate noise but is clearly behind DFN and GTCRN-class models on non-stationary noise. Good for singing-safe light cleanup because it is fast.

### 1.3 Newer small open models (2025-26)
- **GTCRN:** about 48K parameters and 33 MMAC/s; ONNX streaming conversion exists; reported real-time factor 0.07 on an i5-12400. Aimed at beating RNNoise ([repo summary](https://docsearch.algolia.com/mcp/docs/repo/xiaobin-rong/gtcrn)). Licence not shown; verify. Trained on DNS3 and VCTK-DEMAND, at 16 kHz [KNOWLEDGE], so it is band-limited for a music-quality voice app.
- **DPDFNet (Dec 2025):** a DeepFilterNet2 improvement with 2.5-3.5M params, causal, 20 ms window, 10 ms hop, 2 frames lookahead. Training includes reverb with early-reflection targets, so it aims to suppress late reverb ([arXiv](https://arxiv.org/html/2512.16420v2)). The paper gives NPU timings only, no CPU timing and no stated code licence. Worth tracking at [github.com/ceva-ip/DPDFNet](https://arxiv.org/html/2512.16420v2) (link taken from the paper), not yet a safe pick.
- **Other lightweight 2025 designs** (UL-UNAS, LiSenNet, CoFi-Lite) show up in search ([UL-UNAS](https://arxiv.org/html/2503.00340v2), [LiSenNet](https://arxiv.org/pdf/2409.13285)). Treat as research references; code and weights maturity not checked.
- **Runtime:** ONNX Runtime (MIT) [KNOWLEDGE] has C/C++ and Rust (`ort` crate) bindings. Use a single-threaded CPU session with pre-allocated buffers for the audio thread.

### 1.4 NVIDIA Maxine / Broadcast SDK, not recommended
- Effects: denoise, combined denoise + room-echo removal, dereverb, super-resolution, Studio Voice. Windows SDK supports x64 and ARM64 ([docs](https://docs.nvidia.com/maxine/afx/latest/)).
- Needs RTX Tensor-core GPUs. Windows support is Turing/Ampere/Ada, and GTX cards are excluded. Studio Voice low-latency has 80 ms algorithmic latency. Models are downloaded per feature and per GPU from NGC ([R14 notes](https://forums.developer.nvidia.com/t/maxine-r14-release-notes-and-highlights/318615)).
- Access is shaky: forum users in 2025-26 report removed GitHub SDKs, NGC 402 errors and redirects to enterprise evaluation (same thread). The NVIDIA-hosted licence found is evaluation-only. Verdict: NVIDIA-only, licence-blocked, and not for a personal app that must run on any PC.

### 1.5 Krisp SDK
- The historical Krisp SDK page lists a C library for Windows/macOS/iOS/Android, noise suppression, VAD, de-reverberation and noise-level detection, with pricing only via a sales contact form ([2020 archive](https://webcf.waybackmachine.org/web/20200817033705/https://krisp.ai/sdk)).
- The 2025 VIVA SDK is aimed at voice-AI agents and is server-side ([press release](https://www.businesswire.com/news/home/20250716580385/en)).
- Verdict: commercial, B2B, contact-sales. Not realistic for a personal project. Skip.

---

## 2. De-reverb

| Option | Notes |
|---|---|
| **Neural denoiser that also dereverbs** (DPDFNet-style, Maxine Studio Voice) | Best quality, but open CPU models with proven dereverb are scarce. DPDFNet is the one to watch. |
| **WPE (weighted prediction error)** | Classical multichannel/single-channel late-reverb removal. Mature in Python ([nara_wpe](https://github.com/danielhkl/nara_wpe)); online low-delay variants exist in research ([paper](https://arxiv.org/abs/2406.09821)). No well-known permissive real-time C++/Rust implementation found. |
| **DIY spectral late-reverb suppressor** | [KNOWLEDGE] Estimate RT60, then subtract an exponentially decaying late-reverb power estimate in the STFT domain (Habets/Lebart-style). Cheap, about 20 lines per bin, and can use the calibrated RT60 directly. Pick this as the default dereverb. |

Recommendation: ship a simple RT60-driven spectral suppressor first. Add a neural option when a CPU dereverb model with a clear licence appears. Dereverb of any kind trades off against voice naturalness, so keep strength at 0-60%.

---

## 3. De-plosive, de-esser, compressor, limiter, saturation

No library needed for most of these; they are small, well-known DSP blocks.

- **De-esser:** split-band (compress only the sibilant band) is gentler; wideband sidechain ducks the whole signal, so timing is critical ([Wikipedia](https://en.wikipedia.org/wiki/De-essing)). Sibilance sits around 3-6 kHz for male and 6-8 kHz for female voices (same page). Implement a dynamic bell/shelf around the detected centre frequency.
- **De-plosive:** [KNOWLEDGE] Detect low-frequency bursts (energy below about 150-200 Hz that spikes without matching mid/high-frequency energy), then duck only the low band for 20-50 ms. Often combined with a 80-100 Hz high-pass.
- **Compressor/limiter/saturation:** write your own (feed-forward, soft knee, look-ahead peak limiter, tanh/asymmetric waveshaper with oversampling). Reference code: Airwindows (MIT) and Faust libraries [KNOWLEDGE]. If you use JUCE, `juce::dsp` has Compressor/Limiter/Oversampling, but then JUCE licensing applies.
- **ChowDSP libraries** are GPL [KNOWLEDGE]; avoid copying into closed code.

---

## 4. Auto-EQ and "auto mixing"

### 4.1 How iZotope Nectar Vocal Assistant works (published)
- Three-stage design: user preferences (vibe and intensity), a machine-learning classifier of the audio, then "intelligent DSP" that sets module parameters from measured properties such as dynamic range, pitch contour and sibilance ([iZotope: assistive audio](https://www.izotope.com/en/learn/izotope-and-assistive-audio-technology)). For Ozone, the ML stage produces a target EQ curve (same page).
- Nectar Vocal Assistant listens for level inconsistencies, resonant peaks, timbre variation, harsh frequencies, sibilance and dynamics; in Nectar Pro it also detects sung/rapped/spoken. It sets subtractive EQ first, then compression (algorithm, attack, release, threshold), a de-esser after EQ, an auto-level that targets about -8 dB RMS, and reverb after EQ. Vibes are Vintage, Modern and Dialogue, plus an intensity control ([iZotope how-to](https://www.izotope.com/en/learn/how-to-mix-vocals-with-nectar-3-vocal-assistant.html)).
- Per the docs, the Assist pass analyzes input level, sets a character EQ and dynamics from the chosen vibe, learns frequency content to place subtractive bands, sets de-esser cutoffs and threshold if sibilance is detected, reads pitch to set the vocal register for pitch correction ([Vocal Assistant docs](https://s3.amazonaws.com/izotopedownloads/docs/nectar300/en/vocal-assistant/index.html)).
- The exact decision logic and numeric targets are not published.
- Takeaway: it is measurement-driven rule logic plus per-style presets, not a magic model. Hlasivka can do the same: measure, compare to a target, set bounded corrections.

### 4.2 Academic automatic-mixing work
- Differentiable mixing console: a controller network predicts EQ/compressor/reverb parameters per track, trained through differentiable emulations ([Steinmetz et al.](https://arxiv.org/pdf/2010.10291v1.pdf)). Not usable as a single-track EQ tool.
- DiffVox (2025): fits differentiable parametric EQ, compression, delay and FDN reverb to real vocal tracks from 70 MedleyDB and 365 private tracks. It finds a non-Gaussian parameter distribution, with high-pass and low-shelf moving together and spaciousness and brightness as main variation axes ([arXiv](https://arxiv.org/html/2504.14735v1)). Useful as evidence for what real vocal chains look like, but I could not extract default values.
- Review of intelligent music production: [De Man et al., WIMP 2017](https://www.open-access.bcu.ac.uk/4968/1/WIMP2017_DeManEtAl.pdf).

### 4.3 Target curves
- **Long-term average speech spectrum (LTASS):** a 2026 measurement (12 talkers, 720 sentences) gives a broad maximum around 250-500 Hz, roughly flat from 2 to 6.3 kHz, and a steep fall above 10 kHz (about -15 to -18 dB/oct). Males are much stronger below 200 Hz. Sentences without sibilants are about 8 dB lower from 5 to 20 kHz, so high bands vary a lot ([Acta Acustica 2026](https://acta-acustica.edpsciences.org/articles/aacus/pdf/2026/01/aacus260033.pdf)). Use as a reference shape for "natural", not as a final tone target.
- **Practical podcast/broadcast voice moves** (rule-of-thumb source): high-pass about 80 Hz (100-120 Hz for high voices), mud cut at 200-400 Hz, presence boost of 2-3 dB around 1-3 kHz, gentle 4-8 kHz harshness dip of at most 3-4 dB ([Cleanvoice guide](https://cleanvoice.ai/blog/podcast-eq/)). A blog is weak evidence, but it matches common engineering practice.
- **Approach for Hlasivka:** define 3 to 4 target curves in third-octave bands (Natural/LTASS, Broadcast, Pop-bright, Warm). Measure the user's long-term spectrum over active-speech frames only. Compute the difference, smooth it, clamp each band to about +/-6 dB, and cap total boost. Apply it with a linear-phase FIR or 6-8 biquad bands, scaled by an "intensity" control (same idea as Nectar's intensity).
- Loudness targets for output: see section 9.

---

## 5. Pitch detection (tuner and autotune)

| Option | License | CPU/latency | Notes |
|---|---|---|---|
| **YIN / McLeod MPM** (own code or [sevagh/pitch-detection](https://github.com/sevagh/pitch-detection), C++, also YIN, pYIN and probabilistic MPM) | MIT | Very cheap; needs about 2-3 periods of audio, so about 25-40 ms window for low male voice [KNOWLEDGE] | Best default for live tuner/autotune. The library returns one pitch per chunk, so you chunk it yourself. A Rust MPM version is linked from the same page. |
| **pYIN** | Library-dependent; the C++ library above includes it, Rust crates `pyin` exist ([docs.rs](https://docs.rs/crate/pyin/latest)) | Needs HMM/Viterbi over frames, so more latency than YIN | Better for offline analysis (vocal range calibration). |
| **SwiftF0** (2025) | Not stated in the paper; check [lars76/swift-f0](https://arxiv.org/html/2508.18440v1) | About 96K params; 5 s of audio in 133 ms on CPU, about 42x faster than CREPE; 91.8% harmonic mean at 10 dB SNR vs 79% CREPE ([paper](https://arxiv.org/html/2508.18440v1)) | Best modern small neural tracker. No streaming latency published. ONNX not mentioned; verify. |
| **FCPE** | ONNX conversion is MIT, from MIT weights ([HF](https://huggingface.co/Scicom-intl/fcpe-onnx)); paper is CC BY-NC-SA | 10.6M params, 16 kHz, 10 ms hop. RTF 0.0062 on RTX 4090, no CPU numbers ([paper](https://arxiv.org/html/2509.15140v1)) | Robust in noise; heavier than SwiftF0. |
| **CREPE / RMVPE** | CREPE is MIT [KNOWLEDGE] | CREPE 22M params, about 141 GFLOP/s (same FCPE paper); RMVPE 90M params | Too heavy for a CPU live path. RMVPE is mainly used inside RVC. |

Pick: MPM/YIN for the live path, SwiftF0 (if licence allows) as optional robust path and for calibration.

---

## 6. Pitch shifting, formant preservation, autotune, harmonizer

### 6.1 Time/pitch engines
- **signalsmith-stretch** (MIT, C++11 header-only; Rust wrapper by Colin Marc; also Web Audio): handles multi-octave pitch shift, a tonality-limit option, and formant shift/compensation (needs a rough f0 via `setFormantBase`). Its author says formants are not as sharp as monophonic PSOLA. Reports `inputLatency()`/`outputLatency()`; no CPU figures published ([repo mirror](https://gh.r-mj.com/Signalsmith-Audio/signalsmith-stretch)). Pick as primary for harmonizer and voice-changer effects.
- **Rubber Band** (GPL v2+ or commercial): R3 engine has higher quality but much higher CPU. v3.1 added `OptionWindowShort` and `OptionPitchHighSpeed` to cut CPU and delay for real time. Formant preservation arrived in v1.2, and independent formant shifting in v3.0 (R3 only). v4.0 adds `RubberBandLiveShifter` for pitch-only live use ([changelog](https://raw.githubusercontent.com/breakfastquay/rubberband/default/CHANGELOG)). Strong fallback, but GPL or paid. The JUCE forum has real-time examples ([thread](https://forum.juce.com/t/realtime-rubberband-pitchshifter-working-example/46874)).
- **PSOLA** (own implementation): [KNOWLEDGE] pitch-synchronous overlap-add on a clean monophonic voice gives the most natural formant-preserving shift for small corrections (autotune range, under about 4 semitones). Needs reliable pitch marks. This is the standard core of hard autotune.
- **WORLD vocoder** (modified BSD, no patents claimed; F0, spectral envelope, aperiodicity analysis/synthesis; has a real-time synthesis function) ([repo](https://github.com/mmorise/World)). Good for analysis-modify-resynthesis effects (gender, robot, whisper). Latency is higher than PSOLA and analysis is not truly streaming, so use for offline and "buffered" effects rather than the tight live loop [KNOWLEDGE].
- Other: Bungee ([kupix/bungee](https://github.com/kupix/bungee)) appeared in search; SoundTouch (LGPL) and Elastique (commercial) exist [KNOWLEDGE]. Not evaluated.

### 6.2 Autotune/pitch correction
- Open options are thin: X42 Autotune has no formant compensation; MXTune is GPL3 with a weak algorithm; Zita-AT1 and Autotalent are GPL ([Ardour thread](https://discourse.ardour.org/t/open-source-pitch-correction-with-formant-shift/111619)).
- Recommended build: MPM/YIN tracker, then a note-snap stage (scale/key, retune speed 0-100 ms, hysteresis, vibrato-preserving smoothing), then PSOLA or signalsmith-stretch with formant compensation. Retune speed 0 gives the hard "T-Pain" effect.
- Harmonizer: 1-3 parallel signalsmith-stretch instances (or Rubber Band live), each at a fixed interval or scale-aware, with small detune and delay. Expect noticeable CPU cost per voice.

---

## 7. Reverb
- **Dattorro plate** (from the 1997 paper): a few allpass and delay lines, tiny CPU, nice for vocals. Examples: [el-visio/dattorro-verb](https://github.com/el-visio/dattorro-verb); Faust has `dattorro_rev` ([Faust reverbs](https://faustlibraries.grame.fr/libs/reverbs/)).
- **FDN** (feedback delay network): more controllable decay and density, also used by DiffVox. Faust has `fdnrev0`, `zita_rev_fdn` and `zita_rev1`; reference code at [jatinchowdhury18/Feedback-Delay-Networks](https://github.com/jatinchowdhury18/Feedback-Delay-Networks) (licence not checked). Faust libraries are LGPL with exceptions per the page; the Faust compiler can also emit C++ or Rust.
- Pick: own small Dattorro or 8-line FDN; RT60 control maps naturally from the FDN feedback gains. Add a high-cut inside the loop for vocal-friendly decay.

---

## 8. Voice-changer effects
Compose from the blocks above: pitch/formant shift (signalsmith-stretch), ring mod, bit crusher, vocoder (own), whisper (noise-excited WORLD/LPC envelope), robot (fixed-f0 resynthesis), chorus/flanger, radio filter. All are cheap. No library needed.

---

## 9. Loudness (EBU R128 / ITU-R BS.1770)
- **libebur128** (C, MIT): momentary, short-term and integrated loudness, loudness range, true peak, all sample rates ([repo](https://github.com/jiixyj/libebur128)). Release 1.2.6, mature.
- **ebur128 Rust crate** (MIT): port of libebur128, same results and comparable performance, optional C API; version 0.1.11 dated 2026-10-26 ([docs.rs](https://docs.rs/crate/ebur128/latest)).
- Use momentary/short-term loudness for the output meter and an AGC/level target. Typical targets are -16 LUFS for stereo podcasts and -23 LUFS for EBU broadcast [KNOWLEDGE]. For live use, a K-weighted sliding window is enough; don't wait for integrated loudness.

---

## 10. Real-time AI voice conversion
| Option | Latency / hardware | License | Notes |
|---|---|---|---|
| **RVC** (Retrieval-based VC WebUI) | About 170 ms end-to-end, about 90 ms with ASIO ([repo](https://github.com/RVC-Project/Retrieval-based-Voice-Conversion-WebUI)). Wants an NVIDIA GPU (CUDA), with DirectML/CPU paths. | MIT | Large ecosystem. Python/PyTorch, not embeddable in C++/Rust without wrapping. Quality varies with training data. |
| **w-okada voice-changer** (RVC, so-vits-svc, DDSP-SVC, Beatrice) | Standard Windows build runs on a strong CPU; CUDA and DirectML builds also exist ([README](https://www.github.com/w-okada/voice-changer/blob/master/README_en.md)). | Licence not stated; Beatrice JVS is not MIT; some bundled voices carry usage rules | A ready Windows app. Can be run as a separate process or virtual device rather than integrated. |
| **Beatrice 2** | CPU or GPU, claims sub-50 ms ([model card of a third-party voice](https://huggingface.co/SatiricalGuru/beatrice-voice-models), MIT per that card) | Trainer licence unclear; check | Low-latency, but the quality ceiling is lower. |
| **LLVC** (Koe AI) | Under 20 ms at 16 kHz and RTF about 2.8x real time on an i9 CPU; RVC no-f0 about 190 ms by comparison ([paper](https://arxiv.org/pdf/2311.00873)) | Not stated in paper; check [repo](https://github.com/KoeAI/LLVC) | Any-to-one, trained from an RVC teacher. Most promising for CPU, but 16 kHz output. |
| **RT-VC** | 61 ms on an Apple M3 CPU ([paper](https://arxiv.org/html/2506.10289v1)) | Checkpoints will not be released, due to impersonation worries | Not usable. |
| **Seed-VC** | About 430 ms latency on an RTX 3060 laptop ([README](https://raw.githubusercontent.com/Plachtaa/seed-vc/main/README.md)) | Not stated on that page | Zero-shot, but too slow for live use. |

**Recommendation:** treat AI voice conversion as an optional, separate plug-in process (Python or ONNX sidecar) behind a virtual audio device. Do not make it part of the core engine. Latency above about 100 ms is noticeable when monitoring yourself.

**Ethics and law:**
- Only convert to voices you have consent for. Do not ship third-party celebrity voice models. Model cards like the Trump voice on HF show no consent notes.
- EU AI Act Article 50 transparency/deepfake rules apply from 2 August 2026. A private, non-professional user is not a "deployer", but the provider's marking duty still applies; generative systems already on the market have until 2 December 2026 for marking/detection ([DLA Piper summary](https://www.dlapiper.com/en-gb/insights/publications/2026/08/the-eus-new-guidelines-on-ai-transparency)). If Hlasivka is only a personal tool this likely does not bite, but if you ever distribute it with voice cloning, get legal advice.
- Add a visible "AI voice active" indicator and a consent checkbox for custom models.

---

## 11. Calibration measurement notes
- **Noise floor:** [KNOWLEDGE] 3-5 s of silence; take the 10th-percentile frame RMS and the per-band noise spectrum (third-octave). Reject frames that contain speech by checking a VAD and spectral flux.
- **RT60 from a clap (ISO 3382 style):** [KNOWLEDGE] capture the clap, band-filter, compute Schroeder backward integration of the squared signal, fit the decay slope on -5 to -25 dB (T20) or -5 to -35 dB (T30), then extrapolate to 60 dB. A clap is noisy, so average 3-5 claps and discard fits with low R^2. Needs a decay of at least 25 dB above noise.
- **RT60 from speech (blind):** classical methods work on decay tails after speech offsets (Ratnam-style maximum-likelihood, [paper](https://www.ee.columbia.edu/~dpwe/papers/Ratnam03-reverb.pdf)). A small CRNN (369K params) estimates T60 with mean error of 0.21 s on 8 s clips at 16 kHz ([Universal Deep Room Acoustics Estimator](https://arxiv.org/pdf/2109.14436v1.pdf)); code is on Code Ocean, not C++. For a personal app, offer "clap" as primary and "speech tail analysis" as a rough fallback.
- **Sibilance frequency:** [KNOWLEDGE] have the user read a sibilant sentence; compute the spectral centroid or peak of 3-10 kHz energy on frames with high HF/LF ratio; take the median. Sanity band 3-6 kHz male, 6-8 kHz female ([Wikipedia](https://en.wikipedia.org/wiki/De-essing)).
- **Plosives:** [KNOWLEDGE] prompt "pa pa pa"; measure the peak-to-RMS of the below-150 Hz band against the voiced average; set high-pass/de-plosive threshold.
- **Vocal range:** run the pitch tracker over a "lowest to highest note" prompt, take the 5th/95th percentile of confident f0 values, store in MIDI and Hz.

---

## 12. Recommended component list

| Block | Pick | Fallback |
|---|---|---|
| Noise suppression | DeepFilterNet (3 via Rust libDF or ONNX), MIT/Apache | RNNoise / nnnoiseless (BSD) |
| De-reverb | Own RT60-driven spectral late-reverb suppressor | DPDFNet or other neural model once licence confirmed |
| De-plosive | Own LF-burst detector + dynamic high-pass | Static 80-100 Hz HPF |
| De-esser | Own split-band dynamic EQ driven by calibrated sibilance centre | Static dip in 4-8 kHz |
| Auto-EQ | Own: long-term spectrum vs target curve, clamped +/-6 dB, intensity slider | Fixed preset EQ per voice type |
| Compressor / limiter / saturation | Own small DSP (feed-forward comp, look-ahead limiter, oversampled tanh) | `juce::dsp` blocks (JUCE licence applies) |
| Pitch detection | MPM/YIN (sevagh/pitch-detection or own, MIT) | SwiftF0 (confirm licence); pYIN for offline |
| Pitch shift / harmonizer / formant | signalsmith-stretch (MIT) | Rubber Band R3 / LiveShifter (GPL or paid) |
| Autotune | MPM + scale snap + PSOLA (own) | MPM + signalsmith-stretch with formant compensation |
| Reverb | Own Dattorro plate, FDN as second algorithm | Faust-generated zita_rev1 (check LGPL terms) |
| Voice changer FX | Own chain + signalsmith-stretch + WORLD for resynthesis effects | n/a |
| Loudness | ebur128 (Rust) or libebur128 (C), MIT | Own K-weighted RMS |
| AI voice conversion | Optional sidecar: LLVC (CPU) if licence OK | RVC via w-okada voice-changer (GPU), separate process |
| Runtime | ONNX Runtime (MIT) | Native Rust/C++ ports |

Language note: the stack above is strongest in Rust (libDF, nnnoiseless, ebur128, signalsmith-stretch wrapper). In C++ all of it is available, but JUCE 8 adds a licence decision.

---

## 13. Calibration algorithm outline (step, measurement, parameter it sets)

1. **Level check** (3 s speaking normally): peak and short-term LUFS, clipping flag. Sets input gain so speech peaks sit at about -12 dBFS and warns on clipping.
2. **Silence** (5 s quiet): per-band noise floor and noise-frame RMS. Sets noise gate/expander threshold (floor + about 6-10 dB), the neural denoiser strength (more if SNR is poor), and the VAD threshold.
3. **Clap x 3-5**: Schroeder decay, T20/T30 per octave. Sets dereverb strength and the late-reverb decay constant, and caps the reverb effect's dry/wet to avoid doubling room sound. Also flags rooms over about 0.6 s as "treat or use stronger dereverb".
4. **Read-aloud passage** (about 20 s phonetically balanced text, ideally in Czech and English): active-speech long-term third-octave spectrum compared to the chosen target curve. Sets auto-EQ band gains (clamped), high-pass frequency from the lowest stable energy, and a mud-cut centre if 200-400 Hz excess is large.
5. **Sibilance** (inside step 4 or a separate "sssh" sentence): spectral centroid and peak of the strong HF frames, plus how much louder than neighbouring bands. Sets de-esser centre frequency, bandwidth and threshold.
6. **Plosives** ("pa ta ka" x 5): sub-150 Hz peak vs voiced average. Sets de-plosive threshold and HPF corner.
7. **Dynamics**: crest factor and 10th-90th percentile short-term loudness range from step 4. Sets compressor threshold (near median level), ratio (2-4:1 from range), attack/release, and makeup gain to reach the loudness target. Limiter ceiling at -1 dBTP.
8. **Vocal range** (sirens low to high, 10 s): 5th/95th percentile of confident f0. Sets the tuner display range, autotune clamp, f0 bounds for the tracker (cuts octave errors), and the default formant base for signalsmith-stretch.
9. **Verify pass**: process 10 s of the user's speech through the chain; re-measure loudness, residual noise and sibilance. If any metric is off target by more than a threshold, apply a bounded correction (one iteration only). Store as a profile, with timestamp, mic and room hash.

Implementation rules: every parameter gets min/max clamps; calibration never reads from the live processed signal, only from the raw input; keep the raw measurements, so the user can re-run one step; and expose an "intensity" control per block, in line with the Nectar approach.

---

## 14. Gaps and uncertainties
- Licences not confirmed for: nnnoiseless, GTCRN, DPDFNet, SwiftF0, LLVC, Beatrice trainer, Seed-VC, Dattorro/FDN example repos. Open each LICENSE file before adopting.
- No CPU timing for DPDFNet, FCPE or DFN3 specifically; benchmark on your own machine.
- No official figure for signalsmith-stretch or Rubber Band live latency; measure with your block size.
- Krisp: current (2026) desktop SDK terms not found; only the 2020 page and server-side VIVA info.
- Items marked [KNOWLEDGE] come from general background and were not re-checked against a source.
