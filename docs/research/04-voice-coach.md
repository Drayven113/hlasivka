# Hlasivka - Voice Coach research (2026-12-07)

Legend: **[src]** = taken from a fetched source (URL inline). **[design]** = my own proposal/judgement, not from literature. **[unverified]** = I did not manage to confirm it from a source.
Caveat up front: many competitor comparisons below come from vendor blogs (Singing Carrots, Yoodli) that compete with the apps they describe. Treat "cons" as marketing-tinted.

---
## 1. Singing training apps

| App | What it measures / teaches | Scoring | Gamification | Notes |
|---|---|---|---|---|
| Yousician (Singing) | Pitch and timing against falling-note staff; level curriculum, auto-transpose | Notes right/wrong, shown red/green; stars | Stars, streaks, badges, weekly email | [Comparison](https://singingcarrots.com/blog/yousician-vs-singing-carrots/), [list](https://singingcarrots.com/blog/top-7-ai-vocal-coaches/) |
| Singing Carrots | Free range test, pitch-accuracy test, pitch monitor; AI coach plans sessions from history. Per-note accuracy over time, deviation in **cents**; since mid-2026 also tone qualities (airiness, ring, vibrato, loudness) per the vendor | Cents deviation, per-note trend | Little | Vendor claims 91.5% of exercises stay in the singer's comfortable range - [source](https://singingcarrots.com/blog/yousician-vs-singing-carrots/) |
| Simply Sing | Range detection, transposes songs to your range, song-based lessons | Real-time pitch vs melody; reviewer found it more forgiving than Yousician | Standard | Criticised for little technique/breath teaching - [list](https://singingcarrots.com/blog/top-7-ai-vocal-coaches/) |
| Smule | Karaoke, duets, pitch guide, effects | Pitch vs guide | Social | Not a training app; auto-tune can mask problems |
| SingSharp | Breath detection, resonance transitions, range | n/a | - | Breath-support focus |
| Vocalista | Breathiness/resonance feedback after exercises | n/a | - | iPhone only |
| VOIS | Claims tension, vowel shape, larynx position, "tricky spots" replay, leaderboards | n/a | Leaderboards | Claims unverified |
| Singing Coach AI | Voice summary, song picks by range, AI chat | Summary | - | App Store users complain scores shift after updates, usage cap (3.9 stars/35 ratings) |
| Rate My Singing | Upload a take, 0-100 for pitch, tone, breath, vibrato, expression | 0-100 per category | - | "A scorer, not a coach" |
| Bloom Vocal | Written critique after a recorded take | Descriptive | - | No live feedback |
| VoCo Vocal Coach | Just scales/arpeggios with adjustable pitch/speed | None | - | Shows the value of a plain exercise player |
| Pitch Monitor / Vocal Pitch Monitor, Erol Singer's Studio, Melodics | Not researched in depth (no fetched source) **[unverified]** - Vocal Pitch Monitor is the classic real-time pitch-trace tool; Melodics is keyboard/drum, not voice |

**Reviewer view of Yousician** ([American Songwriter](https://americansongwriter.com/yousician-singing-review/)): liked the technique-oriented lessons and easy falling-note display; found pitch scoring less forgiving than Simply Sing; strongly **disliked** badges/streaks/followers as "emotional manipulation" that guilts you into practising (can turn notifications off). Limited song choice.

**Takeaways for Hlasivka [design]**
- The gap in the market: most apps give right/wrong or a single score. Cents-level, per-note, over-time feedback (Singing Carrots) is what's most "diagnostic". Hlasivka should show a live pitch trace against target + cents readout, and keep history per note.
- Users hate: opaque scores that change, guilt-style streaks, paywalls, strict pass/fail on pitch, needing silence. Mitigate: transparent scoring formula visible in-app, forgiving tolerance tiers, no notifications, local-only.
- Because he sings his own R&B songs, a "take review" mode (record -> analyze phrase by phrase) matters more than karaoke catalog. Smule-style pitch correction is the thing to NOT build into the coach (masks problems).

---
## 2. Speech coaching apps

| App | Metrics | Feedback style |
|---|---|---|
| Microsoft Speaker Coach | Pace (ideal 100-165 wpm, judged over the last few seconds), pitch (flags monotone, no numeric threshold published), filler words, repetitive language (~200-word list), pronunciation, inclusiveness, eye contact | Short live nudges; transcription errors can cause false flags - [MS Learn](https://learn.microsoft.com/en-us/training/modules/develop-confident-presenters-speaker-progress/navigate-speaker-progress-dynamic-presentations) |
| Yoodli | Pace wpm, filler words (which/when), weak words, inclusive language, body language | Timestamped transcript + coaching comments - [Yoodli blog](https://yoodli.ai/blog/what-is-a-speech-coach-app-the-top-six-best-apps) (vendor) |
| Orai | Pacing, energy, conciseness, confidence, fillers, pauses, facial expression | Personalised lesson curriculum, ~$10/mo - [Yoodli comparison](https://yoodli.ai/blog/orai-vs-speeko-what-to-know) |
| Speeko | Pacing, fillers, word choice, talk-time vs others, intonation (monotone), sentiment | Recommendations + warm-ups/notecards, ~$15/mo |
| Ummo / LikeSo | Fillers, clarity, pace; LikeSo gives a letter grade (A+ ... "Uh Oh!") | Gamified grades, impromptu topics |
| Voice Analyst (SpeechTools) | Pitch and volume trend graphs only | No coaching |
| Poised | Not fetched **[unverified]** (commonly described as real-time meeting coach for fillers/pace/clarity) |

**Reference speaking rates** ([VocalImage](https://www.vocalimage.app/en/public-speaking/words-per-minute/)): conversation ~130-160 wpm, presentations 120-150, podcast hosts 140-170, nervous speakers 180-200+. One silent beat at each period reportedly takes a fast speaker from ~185 to ~155 wpm.

**Takeaways [design]**
- Everyone measures pace, fillers, monotone. Almost nobody does well: **pause quality, uptalk, volume consistency, vocal fry/breathiness, speaking pitch drift**. Those are all computable locally from audio and are Hlasivka's differentiators.
- Filler detection needs ASR (Czech!). Local Whisper (multilingual) can transcribe Czech; filler words in Czech ("ehm", "jakoby", "no", "prostě", "vlastně") - needs a user-editable list. Note Whisper tends to drop disfluencies unless prompted, so audio-based "hesitation sound" detection (voiced, steady, low-energy-change segment between words) is a useful fallback **[design, untested]**.
- Feedback style: one or two actionable things per session, not a dashboard of 12 numbers. Show ranges ("your pace: 148 wpm, typical conversation 130-160"), never "bad".
- Avoid judging "correct" pitch for speaking; compare to his own baseline.

---
## 3. What an app can measure objectively from mic audio

Pipeline suggestion [design]: F0 via YIN/pYIN or CREPE-class tracker at 10 ms hop; voiced/unvoiced mask; RMS/dBFS; long-term average spectrum; everything relative to a calibration (mic gain differs, so absolute dB SPL is not available - only dBFS and relative values).

### 3.1 Pitch accuracy (cents)
- cents = 1200 * log2(f / f_target).
- Research on "poor-pitch singers" uses 50 cents (a quarter-tone) as a viable "in tune" threshold for musically experienced listeners; 100 cents was judged too lenient; the authors preferred a statistical criterion (>2 SD from group). Occasional singers singing familiar songs from memory showed mean absolute error ~26 cents and precision (SD) ~50 cents - [Pfordresher et al.](https://pmc.ncbi.nlm.nih.gov/articles/PMC3799299).
- **Accuracy** (mean offset) and **precision** (spread) are distinct - report both. [src]
- Proposed tiers [design]: great <=20 c, good <=35 c, ok <=50 c, off >50 c; judge on the steady part of each note (skip the first ~100-150 ms and glides). For R&B, intentional scoops, riffs and blue notes exist, so offer a "style tolerance" slider and score against his own recorded reference takes, not only a grid.

### 3.2 Stability
- Std dev of cents over the sustained portion (after the onset), and drift (linear slope in cents/sec). Pitch stability is also the basis of the "steady tone" exercise. [design]

### 3.3 Vibrato
- Typical classical rates 4-7 Hz (avg ~5.4-6 Hz); extents about +-50 to 100 cents, wider in opera (e.g. ~+-98 cents opera vs ~+-78 Broadway). See [Larrouy-Maestri et al. 2014](https://orbi.uliege.be/bitstream/2268/158220/1/Larrouy-Maestri_OperaticVoices_JV_2014.pdf), [Shipp/Izdebski summary in PMC](https://pmc.ncbi.nlm.nih.gov/articles/PMC1769352), and a small classical-singer study with mean 4.8 Hz rate, 2.8% extent ([PMC8995401](https://pmc.ncbi.nlm.nih.gov/articles/PMC8995401)).
- Measure: band-pass the f0 contour at 3-9 Hz, rate = dominant modulation frequency, extent = (max-min)/(max+min) per cycle or in cents. [src for method]
- For pop/R&B, vibrato is typically narrower and delayed in onset; so the app should **describe** (rate, extent, onset delay, regularity) rather than score against an opera target. Target: "controllable" - can add/remove at will. [design]

### 3.4 Range, tessitura, passaggio
- Lowest/highest sung notes via a guided glide/step test (see warm-up gate in section 4). Report as note names + comfortable range (where tone quality is stable) separately from "extreme" range. [design]
- Reference speaking f0 (adult): male mean ~115 Hz (SD 21), female ~199 Hz (SD 28) - [Sydney Voice Lab sheet](https://www.sydney.edu.au/content/dam/corporate/documents/faculty-of-medicine-and-health/research/research-centres/sydney-voice-lab/acoustic-analysis-normative-data-reference-sheet-20250416_v4.0-sydney-voice-lab.pdf.coredownload.pdf).
- **Passaggio** cannot be measured as a ground-truth fact; it is a register transition (chest to head/mix). Proxy signals [design, experimental]: a sudden spectral change (drop in H1-H2 or alpha ratio) or f0 jump/crack/flip while ascending a slow glide. Present as "possible transition around E4-G4" with hedging; typical male transition roughly in the E4-G4 area **[unverified - no source fetched]**.

### 3.5 Breath support: maximum phonation time (MPT) and s/z
- Adults typically hold a quiet sustained "ah" ~15-20 s per the Sydney sheet; another clinical compilation gives males ~25-35 s range (avg ~26 for 16-64), females ~15-25 (avg ~21) - [Adult Speech Therapy Workbook](https://theadultspeechtherapyworkbook.com/norms-for-voice/). Sources disagree, so the app should track **personal baseline and trend**, not pass/fail. Take best of 3 tries.
- s/z ratio normally ~0.99-1.40; >=1.4 may suggest glottal inefficiency (same sources). It's a screening hint only.
- MPT depends on effort, lung volume, and motivation; singers usually exceed norms. [design]

### 3.6 Onset quality
- Classify glottal / breathy / simultaneous (balanced) onsets: time from energy onset to stable periodic f0 and HNR; breathy = noise-dominated start, hard glottal = abrupt amplitude with possible creak (irregular f0) just before. **[design - no source fetched; treat as heuristic]**

### 3.7 Resonance proxies
- **Singer's formant:** cluster of F3-F5 near ~3 kHz (F5 ~1 kHz above F3); a quantitative measure proposed (Ls_F >= ~6 dB above what F1/F2 predict) but dependent on loudness and pitch, unreliable at high f0; all male singers in that study showed it - [Sundberg/KTH 1995](https://www.speech.kth.se/qpsr/1995/1995_36_2-3_083-096.pdf).
- Practical proxies for the app [design]: (a) spectral centroid; (b) energy ratio ~2-4 kHz vs 0-1 kHz ("alpha ratio"/singer's-formant ratio) over sustained vowel; (c) LTAS peak between 2.5-3.5 kHz. Report change relative to his own baseline at similar loudness and vowel. Mic frequency response matters (cheap headsets roll off); calibrate with a pink-noise/sweep check or just compare within same mic.
- Pop/R&B singers don't need an opera-style "ring", but presence/clarity in 2-4 kHz correlates with cutting through a mix. Note: a limit of this proxy is that it conflates loudness, vowel and mic.

### 3.8 Voice-health signals: jitter, shimmer, HNR, CPP - **with caveats**
- Praat-style "normal" cutoffs proposed for adult women /a/: jitter(local) <~1.04%, shimmer(local) <~3.81%; the authors stress these are analogies to MDVP norms, **not standardized, software-dependent**, and from 56 young women only - [PMC9445921](https://pmc.ncbi.nlm.nih.gov/articles/PMC9445921). A clinical compilation lists jitter >0.5% and shimmer >=5% as abnormal ([workbook](https://theadultspeechtherapyworkbook.com/norms-for-voice/)) - note the disagreement between sources on jitter (0.5% vs 1.04%).
- HNR: >=20 dB "non-disordered", >=25 dB "clear" ([Sydney sheet](https://www.sydney.edu.au/content/dam/corporate/documents/faculty-of-medicine-and-health/research/research-centres/sydney-voice-lab/acoustic-analysis-normative-data-reference-sheet-20250416_v4.0-sydney-voice-lab.pdf.coredownload.pdf)).
- CPP/CPPS is generally regarded as more robust than jitter/shimmer for connected speech (ASHA 2020 paper exists: https://pubs.asha.org/doi/10.1044/2020_AJSLP-20-00001) but I could **not** retrieve cutoffs **[unverified]**.
- **How to use in the app:** consumer mics + room noise + AGC make jitter/shimmer unreliable. Use them only as **within-person trends** on a standardized task (sustained /a/ at comfortable pitch, same mic, same gain, same distance), show as "clearer / rougher than your usual", never a diagnosis. Persistent change feeds the "see a professional" rule in section 4. Display a visible "not a medical device" note. [design]

---
## 4. Safe-practice guidance to build in

Sources: [Johns Hopkins vocal hygiene for singers](https://www.hopkinsmedicine.org/-/media/entaa-care/documents/vocal-hygiene/vocal-hygiene-for-singers.pdf), [Mount Sinai voice tips](https://www.mountsinai.org/locations/grabscheid-voice-swallowing-center/our-services/professional-performance-voice-care/tips), [The Conversation (speech pathologist)](https://theconversation.com/5-tips-to-take-the-best-care-of-your-voice-for-everyone-who-sings-from-a-speech-pathologist-193222), [NASM/PAMA vocal health](https://www.depts.ttu.edu/music/resources/resource_pdf/NASM-PAMA-Vocal.pdf).

- **Warm-up before range/high-intensity work:** gentle start - humming, lip/tongue trills, straw phonation (~5 min with varied pitch), start mid-range then extend gradually outward; cool-down after. [src]
- **No hard session length in the sources.** Hopkins gives none; NASM says set a reasonable daily limit, take breaks, avoid sudden jumps in practice time. Mount Sinai: during peak demand, "vocal naps" of 15-30 min. So concrete limits are **[design]**: e.g. soft cap ~45 min of active singing per session with a break prompt every ~15-20 min, and a ramp-up rule (do not raise daily total by more than ~20-30% per week). Make these defaults editable and say they are conservative defaults, not research-derived numbers.
- **Hydration:** water consistently through the day (Hopkins ~6-8 glasses; Mount Sinai 2-4 L), humidify dry air, limit alcohol/caffeine, avoid menthol lozenges. App: gentle one-line reminder before sessions, no nagging.
- **Strain warnings (user-reported checklist + audio signals):** The Conversation lists reduced range, constant throat clearing, fatigue, pain, unstable voice, pitch breaks, trouble singing softly - "singing shouldn't cause these". Hopkins: voice changes/hoarseness lasting >2 weeks, pain, swallowing difficulty, coughing blood -> see doctor. Mount Sinai: do not push voice when ill.
- **Audio-triggered soft warnings [design]:** range today much narrower than baseline; HNR/CPP clearly worse than baseline for several sessions; frequent pitch cracks; creak/breathiness increasing within a session. Response: end hard exercises, suggest rest + SOVT cool-down, never say "you have X".
- **Pre-session check-in (10 s):** "Voice today: fresh / ok / tired / sore". If sore/hoarse: only gentle SOVT exercises and speaking work, skip range test and belting.
- **Escalation rule:** two weeks of hoarseness/voice change, pain, or any red flag -> show "see an ENT/phoniatr (foniatr in CZ)" message. Annual voice check is a recommendation in The Conversation piece.
- Disclaimer in onboarding: educational tool, not diagnostic.

---
## 5. Exercise library (22 exercises)

Common scoring conventions [design]: every exercise gives 0-100 composite but the **raw metrics are shown first**; scores always relative to own baseline where norms are weak; three difficulty tiers (Foundation / Working / Performance) unlocked by hitting the Working criteria in 3 of last 5 attempts (not streak-based).

### Singing (13)
| # | Exercise | Goal | Measured | Scoring | Progression |
|---|---|---|---|---|---|
| S1 | **SOVT warm-up** (lip trill / straw hum glides) | Safe warm-up, gate for range tests | Continuity of voicing, f0 glide smoothness, duration | Completion + smooth contour (no breaks); pass/fail gate, not graded | 3 min -> 5 min; wider glide |
| S2 | **Range finder** (slow glide down then up; confirm notes) | Lowest/highest comfortable notes | f0 min/max with stable HNR, crack count | Reports comfortable vs extreme range; trend over weeks | Only unlocked after S1 + check-in "fresh/ok" |
| S3 | **Pitch match - single notes** (app plays, you sing) | Accuracy + precision | cents error mean, SD per note | Tiered cents (<=20/35/50) | Piano tone -> reference only -> note names without playback; wider range |
| S4 | **Interval training** (3rd, 5th, octave, minor 2nd) | Relative pitch | Interval error in cents | Interval size error | Add larger leaps, descending, then unfamiliar sequences |
| S5 | **Scale/arpeggio runs** (5-note, major, minor) | Pitch accuracy in motion | Per-note cents on steady part, timing | Percent notes within tolerance | Slow -> fast, with vowel changes |
| S6 | **Sustained note (messa light)** | Stability, dynamic control | SD cents, drift, RMS stability, vibrato presence | Lower SD = higher; flat loudness | 4 s -> 10 s; add crescendo/decrescendo |
| S7 | **Maximum phonation time** | Breath support baseline | Seconds of voiced /a/ at comfortable pitch & quiet volume | Compare to personal best; norms shown as context only | Best of 3; later "controlled exhale" at fixed dB |
| S8 | **Staccato / breath-pulse** | Onset precision, support | Onset latency to stable pitch, accuracy on first 100 ms | Percent clean onsets | Increase tempo |
| S9 | **Onset trainer** (breathy / balanced / glottal) | Clean onset control | Onset-to-periodicity time, HNR at onset, creak flag | Hit target onset type | Random target type, mixed with pitch changes |
| S10 | **Vowel resonance** (i-e-a-o-u on same pitch) | Even tone across vowels | Spectral centroid, 2-4 kHz energy ratio per vowel, pitch stability | Consistency across vowels (variance), no loudness change | Add ascending pitches; higher pitch |
| S11 | **Register bridge** (slow glide across passaggio zone) | Smooth transition, mix | Cracks/flips, spectral slope change, f0 smoothness | Fewer cracks; descriptive only | Slower to faster, louder to softer; only if range gate passed |
| S12 | **Vibrato awareness** (add/remove vibrato on long note) | Control, not imitation of opera | Rate (Hz), extent (cents), regularity, onset delay | Controllability: can produce straight tone and a vibrato in range ~4.5-7 Hz | Straight -> vibrato at end of note -> variable depth |
| S13 | **Song phrase coach** (your own track/beat, record, review) | Real-world application | Pitch vs your target melody (loaded/mark notes), timing, note-ending stability, breath positions | Phrase-by-phrase heatmap, cents; compare takes | Loop weak phrases; hide target line (memory mode) |

### Speaking (9)
| # | Exercise | Goal | Measured | Scoring | Progression |
|---|---|---|---|---|---|
| T1 | **Habitual pitch find** | Know speaking pitch baseline | Mean/median f0, range, SD in semitones during reading + free talk | Info only, tracked | n/a; recheck monthly |
| T2 | **Pace control** (read a passage, then free talk) | Comfortable rate | Words/min (ASR), articulation rate excl. pauses | In target band (e.g. 130-160 wpm for conversation per [VocalImage](https://www.vocalimage.app/en/public-speaking/words-per-minute/), 120-150 presentations) | Vary pace on cue; harder topics |
| T3 | **Pause practice** | Purposeful pauses | Pause count/length (>250 ms silent), pauses at punctuation vs mid-phrase | % pauses at phrase boundaries; avoid very long dead air | Replace fillers with silence |
| T4 | **Filler hunt** (60-s unscripted topic) | Reduce fillers | Fillers per minute by type (ASR + hesitation-sound detector) | Fillers/min vs own baseline | Longer talks, harder topics, shorter prep |
| T5 | **Expressive pitch** (read same sentence flat / normal / lively) | Avoid monotone | SD of f0 in semitones, f0 range, % time on a single pitch band | Within personal "lively" band; aim for rising vs prior baseline - no published threshold (MS Speaker Coach doesn't publish one either) | Reading -> storytelling -> Discord-style casual |
| T6 | **Uptalk / sentence endings** | Confident statements | Final f0 slope of declaratives (rising end = uptalk) | % statements ending falling/level | Longer sentences; quick-fire Q&A |
| T7 | **Volume and projection** | Consistent volume without strain | RMS dBFS mean/variance, drop-off at sentence ends, clipping | Consistency; warns on clipping/straining (high f0 + loud + pressed HNR) | Whisper -> normal -> projected across room-distance simulation |
| T8 | **Vocal-fry/creak check** | Awareness of creak at phrase ends | Creak % (irregular low f0, low-HNR segments) | Info + trend, not "good/bad" | Reduce at sentence ends |
| T9 | **Clarity/articulation** (tongue-twisters, Czech) | Crisp consonants | ASR confidence/WER vs target text, rate, spectral energy of fricatives | Accuracy percent at increasing speed | Slow -> fast, longer twisters |

**Warm-ups/cool-downs** (S1 and a short "S0 cool-down": gentle hum glide + water prompt) are system exercises, not graded.

Implementation notes [design]: most of these reduce to (f0 track, voiced mask, RMS, LTAS, plus an ASR pass for T2/T3/T4/T9). Build the F0+RMS+spectrum layer first; S3, S6, S7, T1, T5 and T7 need nothing else and give coverage quickly.

---
## 6. Progress tracking and non-childish gamification

Evidence: a mix of the Yousician review and a growth-industry guide. The Yousician reviewer called badges, streaks and followers a distraction and a form of emotional manipulation ([American Songwriter](https://americansongwriter.com/yousician-singing-review/)). [RevenueCat guide](https://www.revenuecat.com/blog/growth/gamification-in-apps-complete-guide): what works is progress feedback, milestones/guided progression, forgiving streaks (e.g. weekly or with freezes), earned badges only; pitfalls: streak anxiety, generic badges, and gamification that replaces real value (a study cited there suggests that can reduce value-adding activity).

Ideas [design]:
1. **Personal-best ledger, not points.** Track bests for: range (lowest/highest comfortable), MPT, mean cents error, pitch SD on sustained notes, speaking pace in band, fillers/min. Show a small "new best" tag with date.
2. **Trend lines with honest noise.** 7-session rolling median plus individual dots; show a band for natural day-to-day variation so a bad day doesn't read as failure. Include voice-condition check-in as an overlay (tired days explain dips).
3. **Skill map instead of levels:** radar-free list of ~8 skills (pitch accuracy, stability, range, breath, onset, resonance, pace, expressiveness) each with Foundation/Working/Performance status and the last evidence. Unlock is evidence-based (3 of last 5), not time-based.
4. **Weekly rhythm, not daily streak:** target e.g. 3 sessions/week; rest days count as correct (voice needs rest). No loss-framing; no push notifications by default.
5. **Before/after takes:** auto-keep a "baseline take" of the same phrase and let him A/B it with a take 4 weeks later (works great for his own songs - far more motivating than a score).
6. **Project goals:** "Get the chorus of my song within 25 cents on 90% notes" - tie exercises to a song he's releasing; progress is tied to a real output.
7. **Session summary, 3 lines:** one win, one focus, one suggested next exercise. Optional export of progress as PNG for sharing.
8. **Quiet visuals:** muted palette, live pitch trace, no mascots/XP/confetti; subtle micro-feedback (small tick when a note is within tolerance).
9. **Weekly "voice health" tile:** HNR/CPP trend + check-in outcomes, green only when stable; amber triggers the section-4 guidance.
10. Transparency: every number has a "how is this computed?" popover (reaction to apps whose scores shift after updates).

---
## Open items / not verified
- Poised, Erol Singer's Studio, Vocal Pitch Monitor, Melodics, Simply Sing user complaints, Reddit threads: not retrieved or only via vendor summaries.
- CPPS normative cutoffs: ASHA 2020 page failed to fetch; look up before shipping.
- Passaggio note ranges, onset-type acoustic criteria, and the practice-time limits are my design heuristics, not cited findings.
- Jitter/shimmer thresholds differ between sources and between software; use only for within-person trend.
- Czech-specific: ASR for filler detection needs testing with Czech speech (Whisper multilingual suggested, unverified for fillers).
