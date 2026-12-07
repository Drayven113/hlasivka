// SecondaryOutput: sends the broadcast mix to a second audio device (the virtual mic, VB-CABLE "CABLE Input").
// The main device and this one run on different clocks, so audio goes through an SPSC float FIFO (>= 200 ms) and an
// adaptive resampler: a slow PI loop on the FIFO fill level (target = 2 blocks) trims the ratio by at most +-0.5 %.
// On underrun it outputs silence and counts it (it then waits until the FIFO is primed again).
// Threading: push() from the main audio thread; pull() from this device's thread; open/close/stats on the message thread.
#pragma once

#include <atomic>
#include <memory>

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_basics/juce_audio_basics.h>

class SecondaryOutput : private juce::AudioIODeviceCallback
{
public:
    SecondaryOutput();
    ~SecondaryOutput() override { close(); }

    // Returns an English error text on failure (empty on success). deviceName must be an output of the current type.
    juce::String open (const juce::String& deviceName, double mainSampleRate, int mainBlock);
    void close();
    bool isOpen() const { return dm != nullptr && dm->getCurrentAudioDevice() != nullptr && ! failed.load(); }
    bool hasFailed() const { return failed.load(); }
    juce::String deviceName() const { return name; }

    void push (const float* mono, int n) noexcept;  // audio thread of the main device
    // Produces n samples (already resampled); also what the device callback calls. Real-time safe.
    void pull (float* out, int n) noexcept;

    unsigned long long underruns() const { return underrunCount.load(); }
    unsigned long long overflows() const { return overflowCount.load(); }
    double latencyMs() const;  // device latency + buffer + FIFO target
    int fillSamples() const { return fifo.getNumReady(); }
    double currentRatio() const { return ratioNow.load(); }
    void prepareForTest (double inRate, double outRate, int outBlock);  // offline use (selftest)

private:
    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const* out, int numOut, int n,
                                           const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override {}
    void audioDeviceError (const juce::String&) override { failed.store (true); }
    void setup (double inRate, double outRate, int outBlock);

    std::unique_ptr<juce::AudioDeviceManager> dm;
    juce::String name;
    std::atomic<bool> failed { false };

    juce::AbstractFifo fifo { 1 };
    std::vector<float> buf, scratch;
    juce::LagrangeInterpolator interp;
    double baseRatio = 1.0, integ = 0.0;
    std::atomic<double> ratioNow { 1.0 };
    int target = 512;
    bool primed = false;
    std::atomic<unsigned long long> underrunCount { 0 }, overflowCount { 0 };
    std::atomic<int> devLatency { 0 }, devBlock { 0 };
    double devRate = 48000.0;
    std::atomic<bool> ready { false };
};
