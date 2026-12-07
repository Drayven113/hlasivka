// Recorder: the audio thread pushes the raw mic input and the final broadcast output into lock-free FIFOs; a worker
// thread drains them into (a) one capture buffer used by calibration steps and coach exercises and (b) the Instant
// Replay ring (last 30 s of the BROADCAST output). Control calls come from the message thread only.
#pragma once

#include <atomic>
#include <vector>

#include <juce_audio_formats/juce_audio_formats.h>

class Recorder : private juce::Thread
{
public:
    static constexpr double kReplaySeconds = 30.0, kMaxCaptureSeconds = 120.0;

    Recorder() : juce::Thread ("Hlasivka recorder") {}
    ~Recorder() override { shutdown(); }

    void prepare (double sampleRate);  // allocates, (re)starts the worker; audio stopped
    void shutdown();

    // audio thread
    void pushRaw (const float* x, int n) noexcept       { push (rawFifo, rawBuf, x, n); }
    void pushBroadcast (const float* x, int n) noexcept { push (bcFifo, bcBuf, x, n); }

    // message thread
    void beginCapture();                     // clears and starts collecting raw input
    std::vector<float> endCapture();         // stops, drains, returns the samples
    bool capturing() const { return capturing_.load(); }
    double captureSeconds() const { return capturedSamples.load() / sr; }
    bool saveReplay (const juce::File& wav, juce::String& errorCs);  // 48 kHz (engine rate), 24-bit mono
    void drainNow() { drain(); }             // for tests / endCapture

private:
    struct Fifo
    {
        juce::AbstractFifo f { 1 };
    };
    void run() override;
    void drain();
    static void push (Fifo& fifo, std::vector<float>& buf, const float* x, int n) noexcept;
    void pull (Fifo& fifo, std::vector<float>& buf, std::vector<float>& scratch, bool toCapture);

    double sr = 48000.0;
    Fifo rawFifo, bcFifo;
    std::vector<float> rawBuf, bcBuf, scratch;
    juce::CriticalSection drainLock, lock;  // worker <-> message thread only
    std::vector<float> capture, ring;
    size_t ringPos = 0, ringFilled = 0;
    std::atomic<bool> capturing_ { false };
    std::atomic<size_t> capturedSamples { 0 };
};
