#include "SecondaryOutput.h"

#include <cmath>

SecondaryOutput::SecondaryOutput() = default;

void SecondaryOutput::setup (double inRate, double outRate, int outBlock)
{
    ready = false;
    devRate = outRate;
    baseRatio = inRate / outRate;
    const int cap = juce::nextPowerOfTwo (static_cast<int> (inRate * 0.4));  // >= 200 ms, here ~400-680 ms of headroom
    fifo.setTotalSize (cap);
    buf.assign (static_cast<size_t> (cap), 0.0f);
    scratch.assign (static_cast<size_t> (juce::jmax (outBlock, 4096) * 2 + 64), 0.0f);
    // One block is being read, so 3 blocks leaves the 2 blocks of headroom that keep the sawtooth of block-wise
    // push/pull from ever dipping below one block (which would underrun).
    target = juce::jmax (384, static_cast<int> (3.0 * juce::jmax (outBlock, 128) * baseRatio));
    interp.reset();
    integ = 0.0;
    primed = false;
    ratioNow = baseRatio;
    ready = true;
}

void SecondaryOutput::prepareForTest (double inRate, double outRate, int outBlock)
{
    failed = false;
    devBlock = outBlock;
    setup (inRate, outRate, outBlock);
}

juce::String SecondaryOutput::open (const juce::String& deviceName, double mainSampleRate, int mainBlock)
{
    close();
    failed = false;
    dm = std::make_unique<juce::AudioDeviceManager>();
    dm->getAvailableDeviceTypes();
   #if JUCE_WINDOWS
    dm->setCurrentAudioDeviceType ("Windows Audio", true);  // shared mode: the virtual cable must not be locked exclusively
   #endif
    auto s = dm->getAudioDeviceSetup();
    s.inputDeviceName = {};
    s.outputDeviceName = deviceName;
    s.sampleRate = mainSampleRate;
    s.bufferSize = 0;
    s.useDefaultInputChannels = false;
    s.inputChannels.clear();
    s.useDefaultOutputChannels = false;
    s.outputChannels.clear();
    s.outputChannels.setRange (0, 2, true);
    auto err = dm->setAudioDeviceSetup (s, false);
    if (err.isNotEmpty() || dm->getCurrentAudioDevice() == nullptr)
    {
        dm.reset();
        return err.isNotEmpty() ? err : juce::String ("device did not open");
    }
    name = deviceName;
    auto* dev = dm->getCurrentAudioDevice();
    devLatency = dev->getOutputLatencyInSamples();
    devBlock = dev->getCurrentBufferSizeSamples();
    setup (mainSampleRate, dev->getCurrentSampleRate(), juce::jmax (devBlock.load(), mainBlock));
    dm->addAudioCallback (this);
    return {};
}

void SecondaryOutput::close()
{
    ready = false;
    if (dm != nullptr)
    {
        dm->removeAudioCallback (this);
        dm->closeAudioDevice();
        dm.reset();
    }
    name = {};
}

double SecondaryOutput::latencyMs() const
{
    if (devRate <= 0) return 0.0;
    return 1000.0 * (devLatency.load() + devBlock.load()) / devRate + 1000.0 * target / (baseRatio * devRate);
}

void SecondaryOutput::audioDeviceAboutToStart (juce::AudioIODevice* d)
{
    devLatency = d->getOutputLatencyInSamples();
    devBlock = d->getCurrentBufferSizeSamples();
}

void SecondaryOutput::push (const float* x, int n) noexcept
{
    if (! ready.load (std::memory_order_acquire)) return;
    int s1, n1, s2, n2;
    fifo.prepareToWrite (n, s1, n1, s2, n2);
    if (n1 + n2 < n) overflowCount.fetch_add (1, std::memory_order_relaxed);
    if (n1 > 0) std::copy (x, x + n1, buf.begin() + s1);
    if (n2 > 0) std::copy (x + n1, x + n1 + n2, buf.begin() + s2);
    fifo.finishedWrite (n1 + n2);
}

void SecondaryOutput::pull (float* out, int n) noexcept
{
    if (! ready.load (std::memory_order_acquire)) { std::fill (out, out + n, 0.0f); return; }
    const int fill = fifo.getNumReady();

    if (! primed)
    {
        if (fill < target) { std::fill (out, out + n, 0.0f); return; }  // still filling after start / underrun
        primed = true;
    }

    // PI loop on the fill level. Fill above target -> consume faster (ratio > base).
    const double err = static_cast<double> (fill - target) / target;
    integ = juce::jlimit (-0.005, 0.005, integ + err * 2e-5 * n / 128.0);
    const double adj = juce::jlimit (-0.005, 0.005, err * 2e-3 + integ);
    const double ratio = baseRatio * (1.0 + adj);
    ratioNow.store (ratio, std::memory_order_relaxed);

    const int need = static_cast<int> (std::ceil (ratio * n)) + 4;
    if (fill < need || need > static_cast<int> (scratch.size()))
    {
        std::fill (out, out + n, 0.0f);
        underrunCount.fetch_add (1, std::memory_order_relaxed);
        primed = false;
        return;
    }

    int s1, n1, s2, n2;
    fifo.prepareToRead (need, s1, n1, s2, n2);
    std::copy (buf.begin() + s1, buf.begin() + s1 + n1, scratch.begin());
    std::copy (buf.begin() + s2, buf.begin() + s2 + n2, scratch.begin() + n1);
    const int used = interp.process (ratio, scratch.data(), out, n, need, 0);
    fifo.finishedRead (juce::jmin (used, n1 + n2));
}

void SecondaryOutput::audioDeviceIOCallbackWithContext (const float* const*, int, float* const* out, int numOut, int n,
                                                        const juce::AudioIODeviceCallbackContext&)
{
    juce::ScopedNoDenormals nd;
    if (numOut <= 0) return;
    pull (out[0], n);
    for (int c = 1; c < numOut; ++c)
        if (out[c] != nullptr) std::copy (out[0], out[0] + n, out[c]);
}
