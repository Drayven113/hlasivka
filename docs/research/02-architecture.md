# Hlasivka: technical architecture research (2026-12-07)

Scope: Windows 11 desktop voice app: mic chain, effects, soundboard mixed into mic, virtual microphone for Discord/OBS/games, ultra-low-latency headphone monitoring (<10 ms round trip target). Solo builder, web-tech background, AI-assisted.

Confidence legend: **[V]** verified on a fetched page, **[S]** from a search snippet or secondary source, **[I]** my inference, not sourced.

---

## 0. Executive summary

- A **virtual microphone needs a kernel audio driver** (or a third-party one). No user-mode-only trick exists for "a new recording device that Discord sees". The realistic hobbyist path is to **not write a driver** and to depend on **VB-Audio VB-CABLE** (the free "donationware" cable), which VB-Audio explicitly allows to be bundled in installers with attribution.
- **<10 ms round trip** is achievable only with a dedicated low-latency path (ASIO / WASAPI exclusive / a good class-compliant USB interface) and only on the monitoring path. The path to the virtual mic can tolerate 20-40 ms and should be a separate, larger-buffered stream.
- **Recommended stack:** C++ **JUCE** audio engine (single process, real-time thread) with a **WebView2 web UI** (JUCE 8 `WebBrowserComponent`), or the Rust alternative below. Both are credible; JUCE is the lower-risk choice for audio I/O, ASIO and licensing clarity.
- "Later premium path": a **custom signed virtual audio driver** (SysVAD fork or licensed Thesycon TVirtAudio) with an EV certificate and Hardware Dev Center account.

---

## 1. Virtual audio device options on Windows

### 1.1 VB-Audio VB-CABLE (recommended for v1)

- Standard VB-CABLE is donationware. VB-Audio's licensing page says it **may be bundled "as is" with freeware or commercial software, including in an installer with silent install**, provided users can clearly identify it as a VB-Audio product, are given the chance to donate or buy a licence, and your docs/installer/site name the origin (vb-cable.com) and say it is donationware. [V] <https://vb-audio.com/Services/licensing.htm>
- **VB-CABLE A+B and C+D cannot be distributed or bundled**; they are sold via the webshop. [V] same page.
- If end users cannot identify VB-CABLE or fund it (a "professional or corporate deployment"), the distributor must buy licences; the page quotes about 3.61 EUR/unit at 100 licences, with a suggested minimum of 100. [V] same page. Not relevant for a personal app, relevant if Hlasivka is ever sold.
- Caveat [I]: the user-facing setup is "install VB-CABLE, then in Discord pick *CABLE Output* as the microphone". Cable's name is fixed (cannot rebrand as "Hlasivka Mic"). Only one cable pair (one virtual mic) in the free edition. Your app renders its final mix into *CABLE Input* (render endpoint); apps record from *CABLE Output*.
- Related: VB-Audio product/shop pages <https://vb-audio.com/Cable/> and <https://shop.vb-audio.com/en/win-apps/11-vb-cable.html> [S].

### 1.2 Voicemeeter drivers

- Voicemeeter (Standard/Banana/Potato) installs its own virtual I/O devices (VAIO) and is also donationware from the same vendor; it is a mixer app, so using it means asking users to install a second, rival-ish mixer. Extra VAIOs are sold separately (VAIOs Extension). [S] <https://shop.vb-audio.com/en/misc/38-vaios-extension.html>, <https://vb-audio.com/Voicemeeter/Donationware.htm>
- Bundling terms for Voicemeeter's drivers are not covered by the VB-CABLE bundling clause I verified; treat as **not bundle-able without asking VB-Audio**. [I] (contact: <https://vb-audio.com/Services/contact.htm>)

### 1.3 Microsoft SysVAD (reference for writing your own)

- SysVAD is Microsoft's sample virtual audio WDM driver (WaveRT miniports, virtual mixer, sample APOs: Swap, Delay, Kws, Aec). Build requires Visual Studio + WDK; it installs with `devcon` and **test signing mode** (`bcdedit /set TESTSIGNING ON`) on dev machines, and all .sys/.dll/.cat must be signed. [V] <https://learn.microsoft.com/en-us/samples/microsoft/windows-driver-samples/sysvad-virtual-audio-device-driver-sample>
- It is a *sample*: you must fork it, strip it down to a single render+capture "cable" pair, add a shared ring buffer to your user-mode service, and own all kernel bugs (BSODs). [I]
- Microsoft's docs on virtual audio devices: <https://learn.microsoft.com/pl-pl/windows-hardware/drivers/audio/virtual-audio-devices> [S].

### 1.4 Open-source virtual audio drivers

- **VirtualDrivers/Virtual-Audio-Driver** (author MikeTheTech): WDK-based, virtual speaker plus virtual mic, MIT for original code and MS-PL for the included Microsoft sample code, Windows 10 1903+ and Windows 11, x64 (ARM64 listed). **Beta; requires test signing** unless a production-signed build is used. [V] mirror copy of README: <https://kzserverkenguru.duckdns.org/VirtualDrivers/Virtual-Audio-Driver> (the mirror is not the canonical GitHub repo; verify the canonical repo and its release signing status before relying on it).
- **Scream** (roovio/scream, warthan07 fork): network audio virtual driver for VMs, not designed as a user-routable virtual mic. [S] <https://github.com/roovio/scream>
- Practical read [I]: these are good as **starting code for the "later" path**, not as a ship-it dependency (unsigned or test-signed means a Secure-Boot-off, test-mode installation, which is unacceptable for normal users and for anti-cheat games).

### 1.5 Commercial driver SDK (premium shortcut)

- **Thesycon TVirtAudio**: virtual Windows input/output devices, virtual ASIO channels, internal mixer, branding customisation, install utility; software-only SDK, ASIO licensed separately, source only under separate agreement, free 90-day eval, **no prices listed (contact form)**, "not for end users". Page does not discuss signing. [V] <https://thesycon.de/eng/virtual_audiodriver.shtml>

### 1.6 Windows platform developments (2025-2026)

- I found **no new Microsoft first-party "virtual microphone" API**. The audio news that matters is: MIDI 2.0 / Windows MIDI Services reached general availability (Feb 2026) [S] <https://www.theregister.com/2026/02/18/microsoft_makes_sweet_music_with/>; and a **new Microsoft/Qualcomm/Yamaha low-latency USB Audio Class 2 + ASIO driver, MIT-licensed, Windows-on-Arm first, public preview slated for 2026 in Canary, also working on Intel** [V, via secondary source] <https://www.neowin.net/amp/microsoft-will-release-a-new-low-latency-audio-driver-for-windows-on-arm-in-2026/>; repo mirror <https://gitee.com/mirrors_microsoft/low-latency-audio> [S]. Treat as "watch this", not as a v1 dependency.

### 1.7 Driver signing for a hobbyist (only matters for the "later" path)

- Attestation signing needs a **Hardware Dev Center (Partner Center) account with at least one EV code-signing certificate** associated; submissions must be signed with SHA-256; CAs listed include DigiCert, GlobalSign, Sectigo, SSL.com, Certum, IdenTrust. [V] <https://learn.microsoft.com/en-us/windows-hardware/drivers/dashboard/code-signing-reqs>
- **Azure Trusted Signing cannot replace the EV cert** for Hardware Program registration or driver signing (Microsoft Q&A moderator, April 2026; secondary but consistent). [V] <https://learn.microsoft.com/en-us/answers/questions/5866910/hardware-program-verification-using-azures-trusted>
- Attestation signing is positioned as non-certified: not Windows Certified, can't be published to Windows Update for retail audiences (that needs WHCP/HLK), and only works for Windows 10 Desktop and later. [V] <https://learn.microsoft.com/en-us/windows-hardware/drivers/dashboard/driver-signing-offerings>
- Microsoft is also removing trust for kernel drivers signed under the deprecated cross-signed root program (blog dated Oct 2026; article body not retrievable, details unverified). [S] <https://techcommunity.microsoft.com/blog/windows-itpro-blog/advancing-windows-driver-security-removing-trust-for-the-cross-signed-driver-pro/4504818> Practical effect [I]: the only sensible ship path for a new driver is Partner-Center-signed.
- **HVCI / memory integrity**: drivers must be HVCI-compatible (no RWX pool, etc.) or they fail to load on systems with memory integrity on, which is the Windows 11 default on many new PCs. [S] <https://learn.microsoft.com/en-us/windows-hardware/design/device-experiences/oem-hvci-enablement>, <https://learn.microsoft.com/en-us/windows-hardware/drivers/driversecurity/implement-hvci-compatible-code>. SysVAD-derived audio drivers are normally HVCI-friendly if you build with current WDK and run the HVCI checks [I].
- Real hobbyist obstacles [I]: EV certs now live on hardware tokens/HSM and are sold to **legal entities** (individuals are often refused or must prove identity heavily); a Czech sole proprietor (OSVC) with an IČO is the realistic route. Cost is on the order of a few hundred USD/year (not verified, check CA pricing).

### 1.8 Recommendation

| Stage | Choice | Why |
|---|---|---|
| v1 | Depend on VB-CABLE; bundle installer per VB-Audio terms, show attribution and a donate link | Zero kernel code, already signed, accepted by Discord/OBS/games |
| v1.5 | Optionally add second cable (user buys VB-CABLE A+B or you guide them) for "soundboard only" bus | A+B cannot be bundled |
| Later (premium) | Own driver (forked from SysVAD / Virtual-Audio-Driver), EV cert, Partner Center attestation signing; or license TVirtAudio | Own branding ("Hlasivka Microphone"), your own latency control, one-click install |

---

## 2. Low-latency I/O on Windows

### 2.1 WASAPI shared (default)

- Default shared-mode buffer is about 10 ms; apps may request smaller only by querying the supported range (IAudioClient3). Since Windows 10 the engine's render latency dropped to ~1.3 ms and capture to ~0 ms, round trip improved by 16 ms (float apps) vs Windows 8.1. [V] <https://learn.microsoft.com/en-sg/WINDOWS-HARDWARE/DRIVERS/audio/low-latency-audio>
- **IAudioClient3** (`GetSharedModeEnginePeriod` / `InitializeSharedAudioStream`): legal periods are multiples of the fundamental period between min and max; inbox HD Audio supports 128 frames (2.66 ms at 48 kHz) up to 480 frames. The minimum is **driver-dependent**. [V] same page; API reference <https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nn-audioclient-iaudioclient3> [S].
- Real-world caveat [V]: a JUCE forum thread reports that on a **Realtek** device and a PreSonus interface, low-latency shared mode offered only a single buffer (480 frames = 10 ms), because the driver advertised min=default=max. <https://forum.juce.com/t/windows-audio-low-latency-mode/42085> Do not assume 2.7 ms; **query it and show the user the real number**.
- A Microsoft Q&A answer calls ~22 ms good for ordinary shared mode, and ~10 ms in exclusive. [V, anecdotal] <https://learn.microsoft.com/en-us/answers/questions/280467/is-it-possible-that-shared-audio-latency-in-wasapi>

### 2.2 WASAPI exclusive

- Data goes straight from the app to the driver buffer, bypassing the engine; no other app can use that endpoint while open. [V] <https://learn.microsoft.com/en-us/windows/win32/CoreAudio/exclusive-mode-streams> (via search + low-latency page)
- Fits singing monitoring when the device is dedicated to Hlasivka [I]. Downsides: locks the mic so Discord/others cannot use it directly (fine, because they should use the virtual mic), requires native sample rate/format (FlexASIO FAQ says the hardware must support the rate, channels and sample type natively). [V] <https://github.com/dechamps/FlexASIO/blob/master/FAQ.md>

### 2.3 ASIO

- ASIO = exclusive mode through a third-party driver. [V] low-latency page above.
- **Licensing:** Steinberg announced in Oct 2025 a **GPLv3 option for the ASIO SDK alongside the proprietary licence**, tied to an OBS partnership. [V] <https://heise.de/-10963451>, <https://cdm.link/open-steinberg-vst3-and-asio/>. Closed-source/commercial apps can presumably still use the proprietary licence agreement; I could not verify its current terms, check <https://forums.steinberg.net/t/asio-license-and-open-source-software/696630> [S]. JUCE/PortAudio/cpal users are not distributing the SDK headers themselves in the same way, but ASIO is a Steinberg trademark: check the logo/name rules. [I]
- **FlexASIO** (dechamps): a generic ASIO driver built on PortAudio backends (WASAPI shared/exclusive, WDM-KS). Suggested low-latency config: WASAPI exclusive, 480-sample buffers. Warns tiny buffers cause dropouts, especially full duplex, and that separate input/output devices with different clocks cause drift/dropouts that ASIO cannot fix. [V] FAQ link above. Useful for **testing** (lets any ASIO host talk to a USB mic) rather than as a shipping dependency.
- **ASIO4ALL**: legacy WDM-KS wrapper; unmaintained in practice and often flaky on Windows 11 [I; community forum search results <https://www.kvraudio.com/forum/viewtopic.php?p=9259195>, not fetched]. Don't depend on it.

### 2.4 Realistic numbers (summary)

These are engineering estimates, partly sourced, not measurements of specific devices [I]:

| Path | Device | Buffer | Approx. round trip |
|---|---|---|---|
| WASAPI shared, classic | any | 10 ms | 20-30 ms |
| WASAPI shared, IAudioClient3 | onboard Realtek | often stuck at 10 ms (see forum thread) | 20+ ms |
| WASAPI shared, IAudioClient3 | class-compliant USB mic/interface | 2.7-5 ms if driver exposes | 8-15 ms |
| WASAPI exclusive | USB mic / Realtek | 64-128 frames @ 48 kHz | 8-14 ms |
| ASIO (vendor driver) | proper interface (Focusrite etc.) | 32-128 frames | 3-8 ms |

Key point: a USB *microphone* adds its own converter + USB packetisation (typically 2-4 ms each direction) and usually **has no headphone/direct-monitor path with true low latency**; the best <10 ms result on a USB mic is exclusive mode at ~128 frames, with a second output device (headphones) running on a different clock, which risks drift (see FlexASIO FAQ). For singing, advise the user to use **the mic's hardware direct monitoring** or an ASIO interface; Hlasivka's software monitoring is for "good enough" ~10-15 ms.

### 2.5 Architecture consequence

Use **two graphs** [I]:
1. **Monitor path** (low latency, small buffer, minimal effects: EQ/comp/light reverb only).
2. **Broadcast path** (to virtual mic; larger buffer 10-20 ms; heavy effects like pitch shift, noise suppression, soundboard).
Either two streams from one input callback with a lock-free FIFO, or one callback with a "lookahead" processing thread. Pitch/voice-changing effects need 10-30 ms of lookahead anyway, so they should never be on the monitor path.

---

## 3. Frameworks

### 3.1 JUCE 8 / 9

- **Licensing (JUCE 8 EULA, Section 1.2 as of the fetched copy):** Starter is **free (perpetual), for revenue or funding up to $20,000 in the previous 12 months**; Indie up to $300,000 ($40/user/month or $800 perpetual); Pro no limit ($175/month or $3,500 perpetual). Cannot mix tiers in one project. [V] <https://juce.com/legal/juce-8-licence/>
- **JUCE 9** is the current release; the forum announcement says **same tiers, same prices, EULA unchanged from JUCE 8**. [V] <https://forum.juce.com/t/juce-9-no-pricing-or-eula-changes/69000>
- **AGPLv3 option:** JUCE is dual-licensed (AGPLv3 or JUCE licence); a closed-source project must use a JUCE licence. [V] <https://forum.juce.com/t/do-i-need-the-starter-or-indie-licence/69021>
- No splash-screen requirement was found in the EULA text I fetched [V]; forum posters also say the splash was dropped for JUCE 8 free licence [S] <https://forum.juce.com/t/help-understanding-licenses/69205>.
- **For a personal/hobby app: Starter = free**; if Hlasivka ever earns above $20k, step to Indie.
- **Web UI:** `WebBrowserComponent` supports the **WebView2 (Chromium Edge) backend on Windows** (needs `JUCE_USE_WIN_WEBVIEW2=1` or static-linking flag; `NEEDS_WEBVIEW2` in CMake), native functions callable from JS (`withNativeFunction`), a **resource provider** so the UI loads from memory/embedded files without a server, and `emitEventIfBrowserIsVisible` to push events to JS. [V] <https://docs.juce.com/master/classWebBrowserComponent.html>. JUCE 8 also ships relays/attachments that bind `AudioProcessorValueTreeState` parameters to frontend state, and a `WebViewPluginDemo` [S] <https://sources.debian.org/src/juce/8.0.6%2Bds-2/examples/Plugins/WebViewPluginDemo.h>, <https://forum.juce.com/t/juce-8-webview-resource-provider/64922>. Known rough edges: JS app reloads after minimise on Windows WebView2 [S] <https://forum.juce.com/t/webview2-in-juce-8-js-app-reloads-after-window-minimize-on-windows/67954>.
- JUCE gives you [I]: WASAPI shared/low-latency/exclusive and ASIO device management in one `AudioDeviceManager`, tested DSP modules, `AudioProcessorGraph`, file readers for the soundboard, plus plugin hosting if you ever want VST3 effects.

### 3.2 Rust options

- **cpal 0.18.2 (Aug 2026)**: WASAPI default host, optional ASIO via `asio` feature (needs ASIO SDK and LLVM/Clang), fixed buffer sizes supported, `realtime` feature raises callback priority. **The README does not mention WASAPI exclusive mode or IAudioClient3**, so cpal on WASAPI is shared-mode-centric and therefore >10 ms realistically; for <10 ms you would need ASIO or custom WASAPI code via the `windows` crate. [V] <https://docs.rs/crate/cpal/latest>
- **nih-plug**: Rust plugin framework (VST3/CLAP); built for plugins, not standalone apps with a device-routing model; not an obvious fit. [S/I]
- **fundsp**: Rust DSP graph library, nice for prototyping effects; fine as the DSP layer inside any host. [S/I] <https://github.com/SamiPerttu/fundsp>
- **Tauri 2** for the UI: WebView2 on Windows; official plugins for global shortcut and autostart. [S] <https://v2.tauri.app/plugin/global-shortcut/>, <https://docs.rs/crate/tauri-plugin-autostart/latest>. Tauri's invoke IPC serialises as strings and is a poor fit for high-frequency meter data; community suggests custom URI protocols or WebView2 `sharedBuffer` for zero-copy, with a caveat that WebView2 may not support streaming responses on custom protocols. [V] <https://github.com/tauri-apps/tauri/discussions/5690>
- Rust verdict [I]: cleaner language and easy single-binary distribution, but you rebuild the "audio device manager + ASIO + exclusive WASAPI" layer that JUCE already provides, and AI help is more reliable for C++/JUCE patterns than for hand-rolled WASAPI COM in Rust.

### 3.3 Other serious options (brief) [I]

- **miniaudio (C)** or **PortAudio**: small, solid I/O libs; PortAudio supports WASAPI exclusive and ASIO; miniaudio supports WASAPI exclusive. Good if you want a thin engine and your own UI. PortAudio low-latency discussions: <https://github.com/PortAudio/portaudio/issues/385> [S].
- **Direct Win32/WASAPI** C++ via Windows SDK: maximum control, most code.
- **Electron/Node UI + native addon**: possible but heavy; Tauri/WebView2 or JUCE's WebView is lighter.

### 3.4 Recommendation and IPC / parameter binding

**Recommended: JUCE 9 (Starter licence) engine + WebView2 UI (React/Svelte/vanilla + Vite).** One process, so no IPC between DSP and UI beyond the in-process WebView bridge.

Binding model [I, based on JUCE's design]:
- All user-visible controls are **parameters in an `AudioProcessorValueTreeState`** (or an equivalent atomic parameter store). The audio thread reads atomics only (never blocks, never allocates).
- JS -> C++: `withNativeFunction("setParam", ...)` or JUCE's parameter relays; C++ side writes to atomics and returns immediately.
- C++ -> JS: a 30-60 Hz **UI timer on the message thread** reads meters (RMS/peak), spectrum and clip flags that the audio thread wrote into lock-free structs, and calls `emitEventIfBrowserIsVisible("meters", {...})`. Never push from the audio thread.
- Presets/soundboard config as JSON persisted by C++; the UI is just a view.
- Resources: serve the built UI from the **resource provider** (embedded as binary data) so there is no localhost server.
- Debug: run the UI from the Vite dev server in debug builds for hot reload.

Fallback if JUCE feels heavy: **Rust (cpal+ASIO or custom WASAPI) engine in a Tauri 2 app**, with audio engine in a dedicated thread, parameters in `Arc<Atomic*>`, meters over Tauri events at ~30 Hz.

---

## 4. How comparable apps are structured

Public detail is thin; this section marks what is documented vs inferred.

- **SteelSeries Sonar**: documented behaviour: it creates **one virtual Windows audio device per mixer channel** (Chat, Game, Media, Aux), sets Game as default output and Chat as the communications device, and applies EQ/spatial/voice clarity/noise reduction through those channels; users are told not to disable them in Device Manager. [V] <https://support.steelseries.com/hc/en-us/articles/16955010049933-Why-do-I-have-so-many-Virtual-devices-in-Windows>. It is part of the SteelSeries GG app, which also has a separate "Engine"/Sonar communication component per its release notes [V, minimal] <https://techblog.steelseries.com/page5/>. Inference [I]: kernel virtual-audio driver + background service/engine + GG UI shell. SteelSeries support also has articles about virtual devices not appearing, i.e. driver install is the common failure point <https://support.steelseries.com/hc/en-us/articles/29437606008973-Sonar-Virtual-Devices-Not-Appearing> [S].
- **NVIDIA Broadcast**: creates three virtual devices: Microphone, Speakers, Camera (NVIDIA Broadcast); it takes your real device, applies AI effects, and exposes the result as a virtual device; NVIDIA advises against setting the Broadcast Speaker as the default output, and advises choosing your real mic inside the app if the Broadcast mic is the default input. [V] <https://www.nvidia.com/en-us/geforce/guides/broadcast-app-setup-guide>. Structure [I]: signed virtual audio driver + background process doing GPU inference + UI.
- **Voicemod**: public architecture docs were not found. Users see a "Voicemod Virtual Audio Device (WDM)" endpoint [S, support/blog results only] <https://voxbooster.com/blog/voice-changer-virtual-audio-device>. Inference [I]: same pattern: own kernel virtual driver + user-mode engine + UI. Treat as unverified.
- **Voicemeeter**: own virtual I/O drivers plus a mixer app; documented in its manual <https://vb-audio.com/Voicemeeter/Voicemeeter_UserManual.pdf> [S].
- **Common pattern [I]:** (1) signed kernel virtual-audio driver with a shared-memory/ring-buffer link; (2) user-mode **audio service/engine** (can be the same process as the UI in a hobby app); (3) UI (often Electron/CEF/web tech); (4) a tray icon + autostart so the virtual device always has a live producer. If the producer app is not running, the virtual mic outputs silence, a major support issue; Hlasivka should start in tray at login and detect "not running".

For Hlasivka v1 with VB-CABLE, items (1) is outsourced; (2)+(3) are one process.

---

## 5. Global hotkeys, autostart, tray, per-app routing

### 5.1 Global hotkeys (soundboard triggers, mute, push-to-talk)

- Win32 `RegisterHotKey` works without admin and is consumed by your app; Tauri wraps it in the global-shortcut plugin. [S] <https://v2.tauri.app/plugin/global-shortcut/>, pitfalls <https://dev.to/hiyoyok/global-keyboard-shortcuts-in-tauri-v2-the-right-way-and-the-wrong-way-2h6d>
- **Limit [I]:** `RegisterHotKey` can't do key-up/down tracking (needed for push-to-talk "hold") or bare modifier/numpad-only combos reliably, and it won't see keys while an **elevated or anti-cheat-protected game** has focus in some cases. For push-to-talk use a **low-level keyboard hook** (`SetWindowsHookEx(WH_KEYBOARD_LL)`) or Raw Input; still blocked from elevated windows unless Hlasivka is elevated too. Feasibility: **High** for normal use, **medium** for games with anti-cheat.
- JUCE has no first-class global hotkey API [I]; add a small Win32 helper (message-only window) that posts to the JUCE message thread.

### 5.2 Autostart

- Simplest: `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` entry (or Startup folder shortcut); Tauri has `tauri-plugin-autostart`. [S] <https://docs.rs/crate/tauri-plugin-autostart/latest> Provide a "start minimised to tray" flag. Feasibility: **High**. (Don't use a Windows service for the UI app; services can't show tray/UI, and audio devices are per-session.) [I]

### 5.3 Tray

- `Shell_NotifyIcon` via JUCE `SystemTrayIconComponent` (or Tauri tray). Feasibility: **High**. [I]

### 5.4 Per-app audio routing

- Windows 10/11 expose a per-app output/input device picker in Settings. The **documented** side is only the system default device and "automatic stream routing" concepts [S] <https://learn.microsoft.com/en-us/windows/win32/coreaudio/automatic-stream-routing>.
- The programmatic per-app route uses the **undocumented `IAudioPolicyConfigFactory` WinRT interface, activated from `Windows.Media.Internal.AudioPolicyConfig`**: the same mechanism the Volume Mixer uses; works on Windows 10 build 19041+ and Windows 11 (22000+ for the modern interface), no admin required. Default device changes use the older `IPolicyConfigVista::SetDefaultEndpoint`. [V] <https://github.com/hoobio/earmark>. Other reference implementations: EarTrumpet <https://github.com/wvware/EarTrumpet/blob/master/EarTrumpet/README.md> [S], Python wrapper <https://pypi.org/project/winappaudiorouter/1.1.0/> [S], NuGet <https://www.nuget.org/packages/WinAudioRoute> [S].
- **Risk:** undocumented, vtable layout changed between Windows builds in the past [I], so pin to tested builds, wrap in a feature flag, and fall back to "tell the user to set it in Windows Settings". Feasibility: **medium-high** (works today; may break after Windows updates).
- Use case [I]: send "Discord output" or "game audio" to a different device without Voicemeeter; the *microphone* side (which app records from which device) is set the same way per app for capture endpoints, but most voice apps already have their own mic picker, so you rarely need it.

---

## 6. Concrete recommended stack (v1)

| Layer | Choice |
|---|---|
| Language/engine | C++20, **JUCE 9** (Starter licence; Indie if revenue exceeds $20k) |
| Audio I/O | JUCE `AudioDeviceManager`: **WASAPI Exclusive or ASIO** device for mic + headphones (monitor path); **WASAPI shared** output to **CABLE Input** (broadcast path) |
| DSP | JUCE `dsp` module: gate, compressor, de-esser, EQ, limiter; pitch/formant via Signalsmith Stretch or Rubber Band (check licences); RNNoise or DeepFilterNet for noise suppression (licences to verify) |
| Soundboard | Preloaded decoded buffers, mixed into the broadcast graph (and optionally monitor); `AudioFormatManager` |
| Virtual mic | **VB-CABLE** bundled per VB-Audio terms (attribution + donate link) |
| UI | JUCE `WebBrowserComponent` with **WebView2**, React or Svelte + Vite, embedded via resource provider |
| DSP <-> UI | Atomics/parameter tree; JS->C++ native functions; C++->JS 30-60 Hz events for meters |
| System integration | `RegisterHotKey` + LL keyboard hook for push-to-talk; HKCU Run for autostart; `SystemTrayIconComponent`; optional AudioPolicyConfig per-app routing behind a flag |
| Installer | Inno Setup or WiX; installs VB-CABLE silently, WebView2 evergreen bootstrapper, app code-signed (see risk list) |
| "Later" | Own signed virtual driver (SysVAD/Virtual-Audio-Driver fork) or Thesycon TVirtAudio; EV cert via a registered business |

Alternative if C++ is a blocker: Rust engine (cpal + `asio` feature, or hand-written WASAPI exclusive via `windows` crate) + Tauri 2 UI. Expect to hit the <10 ms wall because cpal's WASAPI path is shared-mode.

---

## 7. Risks

1. **Latency target**: <10 ms round trip is only realistic on ASIO/exclusive with a good interface; onboard Realtek and many USB mics will not expose small shared-mode buffers (forum evidence above). Mitigation: measure and display actual latency; offer hardware direct-monitor advice; separate monitor and broadcast paths.
2. **Dependency on VB-CABLE**: fixed names, one pair, donationware terms (attribution/donate), no A+B bundling; commercial deployment needs paid licences; users may already have it installed (detect, don't reinstall).
3. **Own-driver path is a cliff**: EV certificate (legal entity), Partner Center account, attestation signing, HVCI compatibility, BSOD risk, Windows update regressions, kernel debugging skill. Do not start it before the app is proven.
4. **Test-signed open-source drivers** (Virtual-Audio-Driver) are not shippable to normal users; they need test mode.
5. **Undocumented AudioPolicyConfig** can break on any Windows update.
6. **Anti-cheat games** may block or flag low-level keyboard hooks and unsigned drivers; global hotkeys may not fire in elevated/protected windows.
7. **WebView2 in JUCE** has had bugs (reload on minimise, debugging friction); runtime must be present (evergreen runtime is standard on Windows 11).
8. **JUCE licence**: Starter revenue cap $20k per 12 months; tiers cannot be mixed in a project; AGPL would force open-sourcing everything. EULA text I read is the JUCE 8 copy; JUCE 9 says terms unchanged, but re-read before selling.
9. **ASIO SDK licensing** changed in Oct 2025 (GPLv3 option vs proprietary); the proprietary terms for closed-source redistribution were not verified; check before shipping ASIO support.
10. **Clock drift**: monitoring on a different device from the mic (two clocks) causes dropouts; need resampling/drift compensation or same-device I/O.
11. **Code signing for the app itself**: unsigned installers trigger SmartScreen warnings; Azure Trusted Signing can sign normal apps (not drivers) but eligibility for individuals/regions should be checked [I, unverified].
12. **Mic left silent**: if the app isn't running, virtual mic is silent; needs tray + autostart + clear status.
13. **Source quality**: items marked [S]/[I] come from search snippets or are my engineering judgement; Voicemod/Sonar internals are not publicly documented.

---

## Sources (consolidated)

- VB-Audio licensing: <https://vb-audio.com/Services/licensing.htm>
- Virtual-Audio-Driver (mirror): <https://kzserverkenguru.duckdns.org/VirtualDrivers/Virtual-Audio-Driver>
- SysVAD: <https://learn.microsoft.com/en-us/samples/microsoft/windows-driver-samples/sysvad-virtual-audio-device-driver-sample>
- Thesycon TVirtAudio: <https://thesycon.de/eng/virtual_audiodriver.shtml>
- Driver signing: <https://learn.microsoft.com/en-us/windows-hardware/drivers/dashboard/code-signing-reqs>, <https://learn.microsoft.com/en-us/windows-hardware/drivers/dashboard/driver-signing-offerings>, <https://learn.microsoft.com/en-us/answers/questions/5866910/hardware-program-verification-using-azures-trusted>
- Low latency audio: <https://learn.microsoft.com/en-sg/WINDOWS-HARDWARE/DRIVERS/audio/low-latency-audio>
- JUCE: <https://juce.com/legal/juce-8-licence/>, <https://forum.juce.com/t/juce-9-no-pricing-or-eula-changes/69000>, <https://docs.juce.com/master/classWebBrowserComponent.html>, <https://forum.juce.com/t/windows-audio-low-latency-mode/42085>
- ASIO/FlexASIO: <https://heise.de/-10963451>, <https://cdm.link/open-steinberg-vst3-and-asio/>, <https://github.com/dechamps/FlexASIO/blob/master/FAQ.md>
- Rust/Tauri: <https://docs.rs/crate/cpal/latest>, <https://github.com/tauri-apps/tauri/discussions/5690>, <https://v2.tauri.app/plugin/global-shortcut/>
- Per-app routing: <https://github.com/hoobio/earmark>
- Sonar / NVIDIA Broadcast: <https://support.steelseries.com/hc/en-us/articles/16955010049933-Why-do-I-have-so-many-Virtual-devices-in-Windows>, <https://www.nvidia.com/en-us/geforce/guides/broadcast-app-setup-guide>
- MS low-latency Arm/ASIO driver: <https://www.neowin.net/amp/microsoft-will-release-a-new-low-latency-audio-driver-for-windows-on-arm-in-2026/>
