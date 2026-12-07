# Hlasivka - competitor feature teardown (as of 2026-12-07)

Method and caveats: built from web search plus page fetches. Reddit itself was not fetchable, so "complaints" come from vendor forums, Trustpilot/G2 aggregates, support articles, and third-party writeups. Several of those are competitor marketing (flagged "biased"). Items marked (unverified) are from general knowledge or search-result titles only. Quotes are paraphrased.

---

## 1. Voicemeeter (Standard / Banana / Potato) - VB-Audio
Sources: [Potato page](https://vb-audio.com/Voicemeeter/potato.htm), [VB-Audio newsletters](https://shop.vb-audio.com/en/content/6-latest-vb-audio-newletters), [forum crackle thread](https://forum.vb-audio.com/viewtopic.php?p=7048)

**Standout features**
- Potato: 8 in / 8 out (5 physical + 3 virtual), buses A1-A5 and B1-B3, 3 virtual audio devices plus virtual ASIO I/O (incl. a 34-channel insert ASIO).
- Per-strip processing: 6-band parametric EQ, compressor, gate, denoiser, pitch shifter/voice modeler, limiter, 3D panning; internal reverb (JustVerb), multitap delay, C5 multiband.
- MME/DX/KS/WDM/ASIO drivers, 32-192 kHz, VBAN network audio, MIDI remote control, macro buttons, API for remote control.
- Donationware, no internet needed, no telemetry (per vendor).
- Latest Voicemeeter release noted on the newsletter page is Oct 2024 (Win 24H2 + Arm64 support, v1.1.1.8 / 2.1.1.8 / 3.1.1.8). Nov 2025 news is VB-Audio Matrix (separate router) and VBAN-Screen, not Voicemeeter itself.

**What feels premium:** Not premium UX; it feels premium for power: zero latency compromises, total routing freedom, free. It is the reference "routing brain" for streamers.

**Complaints:** Steep learning curve; Windows 11 crackling/pops/choppy audio threads are common, usually tied to clock/sample-rate conflicts (ASIO4ALL, Realtek on A1, WDM buffer size) - admin advice is mostly "update, pick a device as A1 or leave A1 empty". Game audio that only uses the default device needs workarounds. Dated 2000s UI, no onboarding, no presets concept. Installer needs admin + reboot.

**Virtual devices:** Own signed WDM drivers (VB-Cable family: "Voicemeeter Input/Aux Input/VAIO3" etc.), plus virtual ASIO. Installer requires reboot.

---

## 2. Voicemod
Sources: [aixploria overview](https://www.aixploria.com/en/voicemod/), [Elgato x Voicemod (Mar 2026)](https://www.corsair.com/newsroom/press-release/elgato-brings-native-voicemod-effects-to-wave-link-and-stream-deck?amp=1), [Voicemod crash guide](https://old.thisiscolossal.com/voicemod-crashing-reddit-fixes-the-ultimate-stability-guide-for-streamers), [VoxBooster comparison (biased)](https://voxbooster.com/blog/voicemod-alternative-discord-2026)

**Standout features**
- 200+ voices including AI voices certified as ethically trained ("Fairly Trained"); Voicelab stacks 100+ effects into custom voices; community voice library (~76k user voices) and soundboard (800k+ sounds).
- Recorder + Instant Replay (scrub back up to 30 s), clean-mic effect, hotkeys, Key Pocket hardware dongle to route processed voice to consoles/phones.
- Mar 2026: Voicemod voice changers ship as VST effects inside Elgato Wave Link (no Voicemod app needed), and soundboards as Stream Deck profiles.

**Premium feel:** Huge instantly-auditionable voice grid, one-click try, strong "fun" branding, community sharing loop, rotating free voices as a funnel, console/mobile reach.

**Complaints:** Subscription cost and rotating free-tier voices (favourite voice disappears); crashes and "virtual mic stops working" after Windows/Discord audio updates, driver conflicts and other apps locking the device; latency claimed in the 150-250 ms range by a rival (unverified, biased); kernel-level driver reportedly flagged by some anti-cheat (rival claim, unverified).

**Virtual devices:** Own virtual audio device (shows as "Voicemod Virtual Audio Device (WDM)" - from search titles, unverified details). Needs reinstall of driver when it breaks.

---

## 3. SteelSeries Sonar (GG)
Sources: [Sonar page](https://steelseries.com/gg/sonar), [virtual devices support article](https://support.steelseries.com/hc/en-us/articles/16955010049933-Why-do-I-have-so-many-Virtual-devices-in-Windows), [GG 116 notes (Jul 2026)](https://techblog.steelseries.com/2026/07/28/GG-notes-116.0.0.html), [Funcom forum thread](https://forums.funcom.com/t/tl-dr-audio-issues-with-steelseries-gg-sonar/251432)

**Standout features**
- Separate virtual channels (Chat, Game, Media, Aux, Mic) each with own volume + EQ; works with any headset/mic on Win10+.
- Presets at scale: 200+ pro and 1M+ community presets, per-game presets added with each release (GG 116 added several), import/share/quick switch.
- AI noise cancellation for the mic, spatial audio, ChatMix balance shown on device tile; Streamer mode (separate stream/monitor mixes); backup device switch (auto-fallback output); onboarding-incomplete error tile.

**Premium feel:** Preset gallery with game names, one-glance mixer, tight integration with headsets/ChatMix dial, a "you haven't finished setup" nag tile.

**Complaints:** Takes over Windows default audio (everything lands in "Game"), many extra devices in Windows Sound list, virtual devices sometimes vanish after updates, issues with other apps (Roon incompatibility thread), positional/stereo oddities with some games. Mic chain is shallow (page only advertises AI noise cancel; no pro compressor/gate story).

**Virtual devices:** Four virtual outputs (Chat, Game, Media, Aux) plus virtual mic; software drivers (vendor does not name the driver in the fetched article).

---

## 4. NVIDIA Broadcast
Sources: [FAQ](https://www.nvidia.com/en-gb/geforce/broadcasting/broadcast-app/faq), [release notes](https://www.nvidia.com/en-gb/geforce/broadcasting/broadcast-app/release-notes/), [Tom's Hardware on Studio Voice](https://www.tomshardware.com/pc-components/gpus/nvidia-broadcast-upgrade-brings-studio-grade-mic-and-lighting-features)

**Standout features**
- Noise Removal (also applicable to incoming audio) with strength slider, Room Echo Removal, and Studio Voice (AI "make any mic sound like a studio mic", four profiles: Default/Bright/Full/Warm in 2.3.0). Studio Voice left beta in 2.2.0 (RTX 3060+). 2.3.0 adds File Processor (apply effects to mp3/m4a/wav/mp4 files). An MCP server is mentioned in the FAQ.
- Runs locally on RTX Tensor cores; models downloaded at install.

**Premium feel:** Dead simple - toggle + slider, per-effect preview. Studio Voice is the "wow" effect.

**Complaints:** RTX-only (GTX unsupported); Studio Voice is heavy on GPU and not recommended while gaming; effects can't all be combined; double-processing if the mic has its own noise removal; ~5-10% perf hit even on an RTX 5090.

**Virtual devices:** Creates virtual microphone, speaker and camera; you pick "NVIDIA Broadcast" in the target app.

---

## 5. Krisp
Sources: [Listener-side accent conversion (Mar 2026)](https://siliconangle.com/2026/03/03/krisp-launches-listener-side-real-time-accent-conversion/), [Krisp review 2026](https://nubiapage.com/krisp-review-2026-windows-login-app-window-download-user-experience-and-faqs/)

**Standout features:** Two-way noise cancellation (outgoing mic and incoming speaker), voice cancellation (suppress other people's voices), AI meeting notes/transcription, Accent AI. Mar 2026: listener-side accent conversion on-device (<200 ms claimed), plus an outbound accent feature from 2025; SDK planned.

**Premium feel:** One big toggle, works in every call app, clear status. Free tier of 60 min/day is a good funnel.

**Complaints:** Voice can sound over-smoothed/robotic with good mics; CPU/battery cost on older laptops; calendar feature loads at startup unwanted; sign-in auth errors; device limits on lower tiers; lifetime-deal customers locked out of newer features; Accent AI coverage narrower than marketing.

**Virtual devices:** Installs "Krisp Microphone" and "Krisp Speaker" virtual devices.

---

## 6. Elgato Wave Link 2 / 3
Sources: [Wave Link 3.0 overview](https://www.elgato.com/ca/en/explorer/products/wave/wave-link-30-redefining-creator-audio-control/), [setup manual](https://www.elgato.com/us/en/explorer/products/wave/wave-link-3-0-software-overview/), [Voice Focus](https://www.elgato.com/explorer/products/marketplace/voice-focus-make-any-microphone-sound-studio-ready/), [release notes list](https://help.elgato.com/hc/en-us/articles/49089802625809-Elgato-Wave-Link-3-2-8-Windows-Release-Notes)

**Standout features**
- Free for everyone (any mic/interface) as of 3.0; rebuilt natively; first-time setup tour.
- Routing as a matrix: inputs down the left, up to 5 named mixes across the top (defaults Personal, Chat, Stream), click "+" to send. Mixes can be renamed with icons and sent to multiple outputs.
- Per-input VST3 (Win) / AU (Mac) effects, unlimited per input, built-in Marketplace (Voice Focus AI noise removal made with ai-coustics at $49.99 one-time; Voicemod VST voices since Mar 2026).
- Gain Lock, Clipguard, Sound Check recording, real-time monitoring, Auto Gain Wizard on newer Wave hardware, Stream Deck plugin, start at login, lock default devices. 48 kHz / 24-bit. Windows 11 / macOS 15+.
- Rapid release cadence (3.0 to 3.2.10 in under a year).

**Premium feel:** Clean matrix UI, guided setup, wizards (gain), marketplace, hardware knobs/Stream Deck tie-in.

**Complaints:** Windows 11 only; VST3 only, no ASIO, effects add latency; audio dropouts reported by users (e.g. [Deadlock forum thread](https://forums.playdeadlock.com/threads/wave-link-audio-cuts-out-randomly.35142)); need to disable Windows audio enhancements manually; app input slots capped (8 + 4).

**Virtual devices:** "Wave Link Audio Driver" installed on first launch; virtual channels appear as in/out devices in other apps.

---

## 7. iZotope Nectar 4 / 5
Sources: [Nectar 4 upgrade page](https://www.izotope.com/en/learn/why-upgrade-to-nectar-4.html), [SOS review](https://www.soundonsound.com/node/4931710), [Nectar 5 (Nov 2026)](https://musicradar.com/music-tech/izotopes-nectar-5-introduces-a-clever-new-way-to-add-effects-to-vocals-one-word-at-a-time)

**Standout features**
- Vocal Assistant: listens to your vocal, builds a chain, shows a compact view with a few knobs (Shape = how closely EQ matches a reference tone, Intensity = compressor threshold) and a Detailed view with the full chain. Nectar 5 adds Custom mode (disable modules, upload a cappella reference, two macros).
- Auto-Level (alternative to compression; learns dynamic range; Target + Mix; Tame Noise so breaths/noise are not boosted). Unmask, De-esser, Gate, Dimension, Reverb, Pitch.
- Voices and Backer (generate harmonies/backing singers). Audiolens: desktop app that extracts tone from a reference vocal into a reusable target library.
- Nectar 5 (released Nov 2026, $249 after intro): Moments (transcribes lyrics; apply effects to selected words), Vocal Stabilizer adaptive EQ, Serial Compressor, 14 modules.

**Premium feel:** "Assistant first, detail second" progressive disclosure; reference-matching as a concept; visual meters that explain what it did.

**Complaints:** Price of top tier; forced matching to very different voices can sound unnatural; Backer cannot mimic a specific singer. It is a DAW plugin only, not a live system-wide chain (no real-time virtual device).

---

## 8. Antares Auto-Tune (Pro / Access -> AutoTune 2026)
Sources: [MusicRadar](https://www.musicradar.com/music-tech/weve-taken-what-artists-love-about-autotune-and-rebuilt-it-for-a-new-generation-of-creators-antares-announces-autotune-2026-and-discontinues-artist-and-access-editions), [SOS review](https://www.soundonsound.com/reviews/antares-autotune-2026)

- Oct 2025: Antares discontinued Auto-Tune Access ($49) and Artist ($349), replaced by AutoTune 2026 ($300 perpetual; also in the Unlimited subscription, $24.99/mo). Auto-Tune Pro mentioned at $459; EFX+ $199 is now the cheapest. So "Access" as an entry tier no longer exists.
- Features: Modern vs Classic (AutoTune 5 algorithm) modes; Speed, Humanize, Flex Tune (limits how much correction is applied, with a visual indicator); Auto Detect voice type; AutoKey (key/scale suggestion); artist presets (Zedd and others). Reviewer measured ~2.3 ms latency in Modern mode (0.8 ms Classic) - real-time capable; highest-quality setting adds 58 ms.
- Premium feel: one big Speed knob, graphical pitch meter, artist-named presets.
- Complaints: expensive perpetual license; lost Artist features (Transpose, Throat/Formant, some odd scales); Flex Tune only in Modern.
- Virtual devices: none; plugin only (VST/AU/AAX).

---

## 9. Logitech G HUB Blue VO!CE (Razer: not researched)
Source: [Logitech G guide](https://www.logitechg.com/en-us/software/guides/blue-voice)

- Signal chain: Input Gain -> EQ -> Signal Cleanup (Noise Reduction, Gate, Compressor, De-Esser, De-Popper, Limiter) -> Effects (pitch, formant, reverb/delay). Stock + community presets browsable in-app; Sampler tool plays/records through the chain with MPC-style hotkeys.
- Premium feel: named, understandable block order; community preset browser; real voice-shaping chain shown to normal gamers.
- Complaints: limited to Blue/Logitech-enabled gear (G522, PRO X 2, G733, Yeti family); G HUB is widely seen as heavy (general knowledge, unverified here).
- Virtual devices: not stated on fetched page (unverified). Razer equivalent (Synapse/Razer Audio Mixer or Nommo/"Razer Surround") was not researched.

---

## 10. Newcomers / adjacent (2025-2026)
- **Elgato Voice Focus** (ai-coustics engine): single-slider AI denoise/dereverb VST, $49.99 one-time - [page](https://www.elgato.com/explorer/products/marketplace/voice-focus-make-any-microphone-sound-studio-ready/). Shows the "one slider" model works commercially.
- **Waves Clarity Vx / Vx Pro**: neural denoise with a main control and surgical multiband in Pro; Ambience Keeping - [page](https://www.prosoundweb.com/waves-now-shipping-clarity-vx-vx-pro-vocal-noise-reduction-plugins/).
- **Altered Real-Time Pro (Isolate)**: desktop app acting as virtual mic; "Biometric" model uses a voiceprint of you to suppress competing speakers, local on CPU - [page](https://www.altered.ai/real-time-pro/isolate/).
- **Voice.ai**: ranked first in a promotional 2026 roundup; claims sub-40 ms, virtual audio driver, cloning from short sample, community voices (affiliate article, unverified) - [roundup](https://dev.to/manolo_dreamsdreams_43/best-ai-voice-changers-of-2026-real-time-voice-cloning-tested-ranked-gii).
- **VoxBooster**: uses audio capture instead of a virtual device/kernel driver (vendor claim, avoids anti-cheat flags) - [post](https://voxbooster.com/blog/voicemod-alternative-discord-2026).
- **Krisp accent conversion** (above) and **Nectar 5 Moments** (word-level effects) are the other notable 2026 novelties.
- **Voice training apps**: Strivocal (live pitch/formant/resonance/volume, transcript with metrics over words, guided practice cards, progress charts, $6/mo, mobile only) - [App Store](https://apps.apple.com/app/id6761196367); a crowd of 2026 singing/pitch coach apps (Tono, Bloom Vocal, Singing Carrots, etc.) - all mobile, none tied to a mic chain.

---

## Best ideas to steal (ranked for a solo-built Windows app)

1. **Assistant-first chain** (Nectar Vocal Assistant): record 10-20 s, auto-build the chain, show 2-3 macro knobs, "Detailed view" for the full chain.
2. **Guided gain wizard** (Wave Link Auto Gain Wizard): read a sentence, set input gain to a target peak/LUFS, lock it (Gain Lock + Clipguard).
3. **One big "Clean" slider + strength per effect** (Voice Focus, NVIDIA, Clarity Vx): denoise with a single amount; expose bands only in Pro view.
4. **Readable fixed block order** (Blue VO!CE): Gain -> EQ -> Cleanup (gate/comp/de-ess/limit) -> Effects, each a collapsible card with a bypass.
5. **A/B and "what did it do" meters**: before/after toggle, gain-reduction meter, gate state LED, loudness number (Nectar-style visibility).
6. **Preset gallery with named, audition-able cards** (Sonar, Voicemod): hover/click to hear on live mic; categories (Podcast, Gaming, Singing).
7. **Reference-voice tone matching** (Audiolens, Nectar Shape): load a reference clip, match EQ curve with a Shape slider.
8. **Matrix routing view with named mixes** (Wave Link): inputs x mixes grid with "+" cells; defaults Personal/Chat/Stream; icons.
9. **Sampler/soundboard through the same chain** (Blue VO!CE Sampler, Voicemod): per-clip destination (stream / chat / headphones) with separate volumes (Wave Link + Voicemod integration).
10. **Instant Replay buffer** (Voicemod, 30 s): always-on rolling record, save-last-N-seconds hotkey; doubles as a voice-training take recorder.
11. **Auto-Level / automatic leveler before compressor** (Nectar): slow leveling with "tame noise" so breaths are not boosted - better than a bare compressor for non-experts.
12. **Setup tour + health tile** (Wave Link tour, Sonar "onboarding incomplete" tile): finish-setup checklist plus a self-test that confirms devices, sample rate, exclusive mode.
13. **Windows audio enhancement check**: detect and offer to disable "Audio enhancements"/Voice Clarity on the mic (Wave Link tells users to do it manually).
14. **Fallback/backup device switch** (Sonar): auto-reroute if headset unplugs; do not drop audio.
15. **Single clock/sample-rate policy**: pick 48 kHz everywhere and show a warning on mismatch - addresses the top Voicemeeter crackle cause.
16. **Latency readout and safe-mode** (Auto-Tune, NVIDIA load warnings): show end-to-end ms and GPU/CPU use; auto-degrade quality if overloaded.
17. **Mic profiles for room/hardware** (NVIDIA Studio Voice Default/Bright/Full/Warm): few named "voicings" rather than raw EQ.
18. **Per-app channels** (Sonar/Wave Link): split Game/Chat/Media; per-app capture rather than hijacking default device (avoid Sonar's complaint).
19. **Voice-print "only me" mode** (Altered Biometric, Krisp voice cancellation): enroll your voice, suppress other speakers - strong in shared rooms.
20. **Tuna/Voicelab-style stackable voice effects** with shareable preset files (JSON) and import/export; community sharing is Voicemod's moat even as a plain file drop.
21. **Soundboard as Stream Deck-like grid with hotkeys + MIDI** (Voicemeeter MIDI, Voicemod/Elgato): and a profile per game/app.
22. **Loudness target presets** (Discord/YouTube/podcast -16 LUFS) shown with a live meter.
23. **Local-only privacy badge** (Voicemeeter, Altered): "no cloud, no account" as a headline feature.
24. **Remote control API / VBAN-style local WebSocket** so Stream Deck, OBS and scripts can drive it.
25. **Honest driver story**: signed driver, clean uninstall button, "repair audio devices" button (the most common support need across Voicemod, Sonar, Voicemeeter).

## Gaps nobody fills well

- **True auto-calibration of a whole chain.** Wave Link wizards only set gain; Nectar's Vocal Assistant works offline in a DAW; nothing does a live, closed-loop "read a paragraph, measure noise floor, plosives, sibilance, room, then set gate threshold, compressor, de-esser frequency, EQ, limiter, and re-check". Also no continuous drift correction (mic moves, room changes, voice tires).
- **Explaining the result.** No tool says in plain words "your noise floor is -52 dB, gate set at -44; you are boomy at 180 Hz".
- **Mic-specific correction.** No consumer app profiles your actual mic + room (a Sonarworks-for-microphones idea) and builds a correction.
- **Voice training tied to the live chain.** Training apps (Strivocal, singing coaches) are mobile-only and analyze raw audio; none shows the processed signal, none works while you game/stream, none gives long-term trends of sibilance, plosives, loudness range, speaking pace, filler words, pitch variety, or fatigue.
- **Live coaching inside calls/streams**: gentle nudges (too fast, too quiet, mic too close) are absent from Krisp/Sonar/NVIDIA.
- **Reliable virtual device lifecycle**: every product with a driver has "devices vanished after update" complaints; no one offers self-healing + diagnostics.
- **Good low-latency AI at modest hardware**: NVIDIA needs RTX; Krisp is CPU hungry; Studio Voice not for gaming. A small CPU-friendly model with a quality/latency dial is open space.
- **Czech/non-English tuning**: most speech models and accent features (Krisp, Backer English-only) focus on English; Czech phonemes (sibilants, ř) are unserved.
- **Preset portability and per-voice (not per-app) profiles**: presets are tied to each app/hardware; none stores "my voice" and re-applies it across mics.
- **Plain-language onboarding for routing**: Voicemeeter power vs Wave Link simplicity - nobody offers an "intent-based" setup ("I want to stream with game audio and music but not in chat") that generates the matrix automatically.

## Not verified / to check next
- Exact driver technology of Voicemod, Sonar, Wave Link, Blue VO!CE, Voice.ai (names or WDM vs APO vs kernel).
- Razer Synapse voice features were not covered.
- Reddit threads (direct); Auto-Tune Pro feature list beyond price; Voicemod 2025-26 version changelog and Voicemod pricing figures.
