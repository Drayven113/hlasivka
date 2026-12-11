// AudioEngine: mic in -> processing -> headphones (monitor) + virtual mic (broadcast), soundboard, recorder.
//
// Signal flow per block (all mono float, chains chunk internally):
//   input (one channel, or L+R average) -> raw tap (Recorder FIFO, PitchDetector, peaks)
//     -> MonitorChain -> [+ monitor pads] -> monitor volume -> headphones          (source "direct")
//     -> VoiceChain -> mute/PTT ramp -> Soundboard (ducking + pads) -> clamp +-1 -> broadcast
//          broadcast -> Recorder replay FIFO, SecondaryOutput FIFO (virtual mic device)
//          source "broadcast": headphones = broadcast mix + monitor-only pads
//   Same device for monitor and broadcast: SecondaryOutput is skipped; the main output carries the monitor mix when the
//   monitor is on and the broadcast mix otherwise.
//
// Threading: setters and start()/stop()/maintain() on the message thread; the audio callback never allocates or locks.
// Parameters: TripleBuffer<ChainParams> read once per callback. Noise profile: Denoiser::setProfile() only fills a
// pending slot and raises an atomic flag that the audio thread adopts inside process(), so the message thread may call
// it while audio runs (never concurrently with itself; this class only calls it from the message thread).
#pragma once

#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <vector>

#include <juce_audio_devices/juce_audio_devices.h>
#include "hlas/dsp/biquad.h"
#include "hlas/dsp/parametric_eq.h"

#include <hlas/analysis/pitch_detector.h>
#include <hlas/triple_buffer.h>
#include <hlas/voice_chain.h>

#include "Recorder.h"
#include "SecondaryInput.h"
#include "SecondaryOutput.h"
#include "Soundboard.h"

class AudioEngine : private juce::AudioIODeviceCallback
{
public:
    static bool isVirtualDevice (const juce::String& name);  // VB-CABLE / Hlasivka / Voicemeeter endpoints
    struct Config
    {
        juce::String inputDevice, monitorDevice, broadcastDevice;  // empty = default (broadcast: "CABLE Input" if present)
        int inputChannel = -1;      // -1 = average of the first two channels, k = mono pick
        bool lowLatency = true;     // WASAPI low-latency shared mode
        int bufferSamples = 0;      // 0 = smallest offered
    };
    struct Info
    {
        bool running = false, secondaryOpen = false, sameDevice = false, denoiserActive = false;
        juce::String deviceType, inputName, outputName, broadcastName;
        double sampleRate = 0, monitorLatencyMs = 0, broadcastLatencyMs = 0, cpuPercent = 0;
        int bufferSamples = 0, inputLatencySamples = 0, outputLatencySamples = 0, chainLatencySamples = 0;
        unsigned long long secondaryUnderruns = 0;
        bool mediaOpen = false, chatOpen = false;
    };
    struct Levels { float monitorPeakDb, broadcastPeakDb, pitchHz, pitchClarity, mediaPeakDb, chatPeakDb; };
    // Sonar-style mixer: Media and Chat are captured from virtual cables (apps play into e.g. "CABLE-A Input", Hlasivka
    // records "CABLE-A Output") and mixed into the headphones; Mic is the level of your voice in the broadcast.
    struct Mixer
    {
        // Sources of a channel: capture device names (a virtual cable's output) and "app:<exe>" for one program's own audio.
        juce::StringArray mediaSrc, chatSrc;
        juce::StringArray mutedApps;  // routed apps whose own output is muted, so they are heard only through the mixer
        float mediaDb = 0.0f, chatDb = 0.0f, micDb = 0.0f, masterDb = 0.0f;  // -60..+6 dB
        float chatMix = 0.0f;                  // -1 = only media, 0 = both full, +1 = only chat
        bool mediaMute = false, chatMute = false, masterMute = false;
        hlas::ChainParams::Eq masterEq, mediaEq, chatEq;  // 8-band EQ per channel (master = the whole headphone mix)
        bool shareMedia = false;  // also send Media into the virtual mic (others hear your music / game)
        float shareDb = -12.0f;
        bool duck = false;       // lower Media while you speak
        float duckDb = -12.0f;   // how far Media drops (-6..-20)
        juce::String presetsJson;  // the user's saved EQ presets (opaque to the engine, kept with the mixer settings)
        Mixer()
        {
            for (auto* e : { &masterEq, &mediaEq, &chatEq })
            {
                e->hpfHz = 0.0f;
                static constexpr float f[6] = { 180.0f, 400.0f, 800.0f, 1600.0f, 3200.0f, 6400.0f };
                for (int i = 0; i < 6; ++i) e->bands[i] = { true, f[i], 0.0f, 1.0f };
            }
        }
    };

    AudioEngine();
    ~AudioEngine() override;

    std::function<void (const juce::String& kind, const juce::String& textCs)> onToast;  // message thread

    // Opens the devices. Failures become Czech toasts; the engine stays usable (silent) and maintain() retries.
    void start (const Config&);
    void stop();
    void maintain();  // every ~3 s from the message thread: reopen lost main / broadcast devices
    juce::StringArray inputNames() const;
    juce::StringArray outputNames() const;
    juce::StringArray deviceTypes() const;
    juce::String currentType() const { return dm.getCurrentAudioDeviceType(); }
    bool vbCableDetected() const;
    static juce::String findCableInput (const juce::StringArray& outputs);

    // --- control (message thread)
    void setParams (const hlas::ChainParams& p)
    {
        const auto& e = p.effects;  // effects only exist in the full chain, so Auto monitoring must use it while any is on
        fxActive = (e.reverb.on && e.reverb.mix > 0.0f) || e.autotune.on || e.harmonizer.on || e.pitch.on || e.voiceFx.type != hlas::VoiceFxType::None;
        params.write (p);
    }
    void setBypass (bool on) { voice.setBypassAll (on); }
    void setMute (bool m) { muted = m; }
    void setPtt (bool enabled, bool down) { pttEnabled = enabled; pttDown = down; }
    // source: 0 = direct (light, low delay), 1 = how others hear you, 2 = auto (full chain only while an effect is on)
    void setMonitor (bool enabled, float volumeDb, int source);
    void setNoiseProfile (const std::vector<float>& binPower);
    void clearNoiseProfile();
    bool hasNoiseProfile() const { return ! noiseProfile.empty(); }
    void setMixer (const Mixer&);  // reopens capture devices whose names changed
    // Sound test: records the raw mic and the processed broadcast side by side (max 15 s), then plays either one into
    // the headphones (live monitor is ducked while it plays). Buffers may be read on the message thread only when idle.
    enum TestState { testIdle = 0, testRecording = 1, testPlaying = 2 };
    void testRecord (double seconds);
    void testPlay (bool processed);
    void testStop();
    int testState() const { return tState.load(); }
    double testPositionS() const { return tPos.load() / sr; }
    double testLengthS() const { return tLen.load() / sr; }
    const std::vector<float>& testRaw() const { return tRaw; }
    const std::vector<float>& testProcessed() const { return tProc; }
    const Mixer& mixer() const { return mix; }

    Info info() const;
    Levels levels() const;
    const hlas::ChainMeters& chainMeters() const { return voice.meters; }
    Soundboard& soundboard() { return board; }
    Recorder& recorder() { return rec; }
    SecondaryOutput& secondary() { return sec; }
    double sampleRate() const { return sr; }

    // Offline processing (selftest, and the engine of the device callback). `in` mono; bc = broadcast mix (post mute and
    // pads), mon = headphone mix (zeros when the monitor is off). Any n.
    void prepareOffline (double sampleRate, int maxBlock);
    void processMono (const float* in, float* bc, float* mon, int n) noexcept;

private:
    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const*, int, int, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override { prepared = false; }
    void audioDeviceError (const juce::String& m) override { mainFailed = true; lastError = m; }
    void prepareProcessing (double sampleRate, int maxBlock);
    void processChunk (const float* in, float* bc, float* mon, int n) noexcept;
    void toast (const char* kind, const juce::String& cs) { if (onToast) onToast (kind, cs); }
    juce::String openMain();
    void openSecondary (bool announce);
    static constexpr int kSlots = 4;  // sources per channel
    struct Chan
    {
        SecondaryInput in[kSlots];
        juce::String name[kSlots];
        std::atomic<bool> act[kSlots] {};
        std::atomic<bool> any { false };
    };
    void openCapture (SecondaryInput&, const juce::String& name, std::atomic<bool>& active, bool announce, const juce::String& label);
    void syncChannel (Chan&, const juce::StringArray& want, bool announce, const juce::String& label);
    void maintainChannel (Chan&, const juce::String& label);
    void applyEq (const std::array<hlas::ChainParams::Eq, 3>&) noexcept;
    void updateMixGains();

    juce::AudioDeviceManager dm;
    SecondaryOutput sec;
    Soundboard board;
    Recorder rec;
    hlas::VoiceChain voice;
    hlas::MonitorChain monitor;
    hlas::PitchDetector pitch;
    hlas::TripleBuffer<hlas::ChainParams> params;
    hlas::ChainParams tmpParams;
    bool fullMonitor() const noexcept { return monitorBroadcast.load (std::memory_order_relaxed) || (monitorAuto.load (std::memory_order_relaxed) && fxActive.load (std::memory_order_relaxed)); }
    std::vector<float> noiseProfile;

    Config cfg;
    double sr = 48000.0;
    int maxBlock = 0;
    std::atomic<bool> prepared { false }, mainFailed { false };
    juce::String lastError;
    std::atomic<bool> sameDevice { false };
    bool started = false, secondaryWanted = false, noCableToastShown = false, secondaryLostToasted = false;
    std::atomic<bool> secondaryActive { false };

    std::atomic<bool> muted { false }, pttEnabled { false }, pttDown { false };
    std::atomic<bool> monitorOn { false }, monitorBroadcast { false }, monitorAuto { false }, fxActive { false };
    std::atomic<float> monitorGain { 0.5f };
    float muteCur = 1.0f, monCur = 0.0f;
    std::atomic<float> monPeak { 0.0f }, bcPeak { 0.0f }, pitchHz { 0.0f }, pitchClarity { 0.0f };

    std::vector<float> rawBuf, bcBuf, monBuf, padAll, padOnly, medL, medR, chL, chR, vL, vR;  // vL/vR: scratch for summing sources and the master mix
    std::vector<float> silence;  // maxBlock zeros: the input while muted
    std::vector<float> shareBuf, shareTmp;  // Media (mono) shared into the virtual mic, per callback / per chunk
    int shareIdx = 0;
    std::atomic<float> shareG { 0.0f };
    std::atomic<float> duckG { 1.0f };  // 1 = ducking off, else the linear gain Media drops to while you speak
    float duckCur = 1.0f, duckHold = 0.0f;
    hlas::ParametricEq peq[3][2];  // [master, media, chat][L/R]
    hlas::TripleBuffer<std::array<hlas::ChainParams::Eq, 3>> eqBuf;
    std::array<hlas::ChainParams::Eq, 3> eqTmp;
    Chan media, chat;
    Mixer mix;
    std::atomic<float> mediaG { 1.0f }, chatG { 1.0f }, micG { 1.0f }, masterG { 1.0f };
    float mediaCur = 1.0f, chatCur = 1.0f, micCur = 1.0f, masterCur = 1.0f;
    std::atomic<float> mediaPeak { 0.0f }, chatPeak { 0.0f };
    std::vector<float> tRaw, tProc;
    std::atomic<int> tState { testIdle }, tPos { 0 }, tLen { 0 }, tTarget { 0 };
    std::atomic<bool> tWhichProc { true };
    int activeInputs = 0, inputChannelMode = -1;
};
