// Soundboard: up to 24 pads, max 8 concurrent voices, ducking of the mic signal while a broadcast pad plays.
// Threading: add/update/remove/play/stopAll/purge on the message thread. process() on the audio thread only; it never
// allocates or locks. Decoded audio is immutable once published; a replaced buffer is retired and freed on the
// message thread (purgeRetired) after the audio thread has dropped every voice that referenced it.
#pragma once

#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <vector>

#include <juce_audio_formats/juce_audio_formats.h>

#include "Storage.h"

struct PadAudio
{
    std::vector<float> data;  // mono, at the engine sample rate
};

class Soundboard
{
public:
    static constexpr int kMaxPads = 24, kMaxVoices = 8;

    Soundboard();
    ~Soundboard();

    void prepare (double sampleRate, int maxBlock);  // allocates; audio stopped
    void setDuckDb (float db) { duckLin.store (juce::Decibels::decibelsToGain (juce::jmin (0.0f, db)), std::memory_order_relaxed); }

    // --- message thread
    // Adds a pad (id is generated when empty). The file is decoded on a background thread (sync = decode inline).
    // Returns the pad id, or empty when full / the file cannot be read (errorCs filled).
    juce::String add (PadConfig cfg, bool sync, juce::String& errorCs);
    bool update (const PadConfig& cfg);  // gain, destinations, loop, trim, name, hotkey, colour (file unchanged)
    bool remove (const juce::String& id);
    std::vector<PadConfig> pads() const;
    bool play (const juce::String& id);  // toggles a looping pad that is already running
    void stopAll();
    void purgeRetired();                 // call regularly (timer)
    std::vector<juce::String> playingIds() const;
    std::function<void (const juce::String& kind, const juce::String& textCs)> onToast;  // message thread
    std::function<void()> onChanged;  // a pad was dropped after a failed background load

    // --- audio thread
    // `voice` (mic signal) is ducked and the broadcast pads are added in place. monAll/monOnly receive the pads for the
    // monitor: monAll = every pad flagged "monitor", monOnly = flagged monitor but not broadcast. Both are overwritten.
    void process (float* voice, float* monAll, float* monOnly, int n) noexcept;
    int activeVoiceCount() const { int c = 0; for (auto& v : voices) c += v.active ? 1 : 0; return c; }  // diagnostics only
    bool anyBroadcastPlaying() const { return duckActive.load (std::memory_order_relaxed); }

    // Decodes + resamples a file to `sampleRate`. Empty result + errorCs on failure.
    static std::unique_ptr<PadAudio> decode (const juce::File& f, double sampleRate, juce::String& errorCs);

private:
    struct Slot
    {
        PadConfig cfg;  // message thread only
        bool used = false;
        std::atomic<const PadAudio*> audio { nullptr };
        std::atomic<float> gain { 1.0f };
        std::atomic<int> flags { 0 }, start { 0 }, end { 0 };  // flags: 1 broadcast, 2 monitor, 4 loop
    };
    struct Voice
    {
        bool active = false;
        int slot = -1, pos = 0;
        const PadAudio* audio = nullptr;
    };
    struct Retired { std::unique_ptr<const PadAudio> a; juce::uint32 atMs; };

    void publishRt (Slot&);
    void install (int slotIndex, const juce::String& id, std::unique_ptr<PadAudio> a);
    int findSlot (const juce::String& id) const;
    void startVoice (int slot) noexcept;

    double sr = 48000.0;
    std::array<Slot, kMaxPads> slots;
    std::array<Voice, kMaxVoices> voices;
    std::vector<Retired> retired;
    std::vector<float> padB, padM, padMo;

    // command FIFO message -> audio: slot index to play, or -1 = stop all
    static constexpr int kCmd = 64;
    std::array<std::atomic<int>, kCmd> cmds;
    std::atomic<unsigned> cmdW { 0 }, cmdR { 0 };

    std::atomic<float> duckLin { 0.398f };
    std::atomic<bool> duckActive { false };
    std::atomic<unsigned> playingMask { 0 };
    float env = 1.0f;
    float atkCoef = 0.0f, relCoef = 0.0f;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
    juce::ThreadPool loader { 1 };
};
