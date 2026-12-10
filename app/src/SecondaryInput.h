// SecondaryInput: captures a stereo input device (a virtual cable's "Output" side, e.g. "CABLE-A Output") for the mixer's
// Media / Chat channels. Mirror image of SecondaryOutput: this device's callback pushes interleaved stereo frames into an
// SPSC FIFO; the main device's callback pulls them through an adaptive resampler whose PI loop holds the fill level at
// ~3 main blocks (+-0.5 % ratio trim). Underrun -> silence + counter, then it re-primes.
// Threading: open/close on the message thread; push from this device's thread; pull from the main audio thread.
#pragma once

#include <atomic>
#include <memory>

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_basics/juce_audio_basics.h>

#include "ProcessLoopback.h"

class SecondaryInput : private juce::AudioIODeviceCallback
{
public:
    ~SecondaryInput() override { close(); }

    juce::String open (const juce::String& deviceName, double mainSampleRate, int mainBlock);  // English error or empty
    void close();
    // deviceName "app:<exe>" captures that application's own audio (WASAPI process loopback) instead of a device.
    bool isOpen() const { return (cap != nullptr || (dm != nullptr && dm->getCurrentAudioDevice() != nullptr)) && ! hasFailed(); }
    bool hasFailed() const { return failed.load() || (cap != nullptr && cap->failed()); }
    juce::String deviceName() const { return name; }

    void push (const float* l, const float* r, int n) noexcept;  // capture thread (r may equal l for mono devices)
    void pull (float* l, float* r, int n) noexcept;              // main audio thread; always fills n frames
    unsigned long long underruns() const { return underrunCount.load(); }
    void prepareForTest (double inRate, double outRate, int outBlock);

private:
    void audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const*, int, int n,
                                           const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override {}
    void audioDeviceStopped() override {}
    void audioDeviceError (const juce::String&) override { failed.store (true); }
    void setup (double inRate, double outRate, int outBlock);

    std::unique_ptr<juce::AudioDeviceManager> dm;
    std::unique_ptr<procloop::Capture> cap;
    juce::String name;
    std::atomic<bool> failed { false }, ready { false };
    juce::AbstractFifo fifo { 1 };          // counts frames
    std::vector<float> bufL, bufR, scrL, scrR;
    juce::LagrangeInterpolator interpL, interpR;
    double baseRatio = 1.0, integ = 0.0;
    int target = 512;
    bool primed = false;
    std::atomic<unsigned long long> underrunCount { 0 };
};
