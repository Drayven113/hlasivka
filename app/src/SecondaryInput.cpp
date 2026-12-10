#include "SecondaryInput.h"

#include <cmath>

void SecondaryInput::setup (double inRate, double outRate, int outBlock)
{
    ready = false;
    baseRatio = inRate / outRate;  // input samples consumed per output sample
    const int cap = juce::nextPowerOfTwo (static_cast<int> (inRate * 0.4));
    fifo.setTotalSize (cap);
    bufL.assign (static_cast<size_t> (cap), 0.0f);
    bufR.assign (static_cast<size_t> (cap), 0.0f);
    const auto s = static_cast<size_t> (juce::jmax (outBlock, 4096) * 2 + 64);
    scrL.assign (s, 0.0f); scrR.assign (s, 0.0f);
    target = juce::jmax (384, static_cast<int> (3.0 * juce::jmax (outBlock, 128) * baseRatio));
    interpL.reset(); interpR.reset();
    integ = 0.0;
    primed = false;
    ready = true;
}

void SecondaryInput::prepareForTest (double inRate, double outRate, int outBlock) { failed = false; setup (inRate, outRate, outBlock); }

juce::String SecondaryInput::open (const juce::String& deviceName, double mainSampleRate, int mainBlock)
{
    close();
    failed = false;
    if (deviceName.startsWith ("app:"))
    {
        const auto exe = deviceName.substring (4).toStdString();
        const auto pid = procloop::rootPid (exe);
        if (pid == 0) return exe + " is not running";
        auto c = std::make_unique<procloop::Capture>();
        if (auto e = c->init (pid, juce::roundToInt (mainSampleRate)); ! e.empty()) return e;
        setup (c->sampleRate(), mainSampleRate, mainBlock);
        c->run ([this] (const float* l, const float* r, int n) { push (l, r, n); });
        cap = std::move (c);
        name = deviceName;
        return {};
    }
    dm = std::make_unique<juce::AudioDeviceManager>();
    dm->getAvailableDeviceTypes();
   #if JUCE_WINDOWS
    dm->setCurrentAudioDeviceType ("Windows Audio", true);  // shared: other apps keep playing into the cable
   #endif
    auto s = dm->getAudioDeviceSetup();
    s.outputDeviceName = {};
    s.inputDeviceName = deviceName;
    s.sampleRate = mainSampleRate;
    s.bufferSize = 0;
    s.useDefaultOutputChannels = false;
    s.outputChannels.clear();
    s.useDefaultInputChannels = false;
    s.inputChannels.clear();
    s.inputChannels.setRange (0, 2, true);
    auto err = dm->setAudioDeviceSetup (s, false);
    if (err.isNotEmpty() || dm->getCurrentAudioDevice() == nullptr)
    {
        dm.reset();
        return err.isNotEmpty() ? err : juce::String ("device did not open");
    }
    name = deviceName;
    auto* dev = dm->getCurrentAudioDevice();
    setup (dev->getCurrentSampleRate(), mainSampleRate, mainBlock);
    dm->addAudioCallback (this);
    return {};
}

void SecondaryInput::close()
{
    ready = false;
    if (cap != nullptr) { cap->stop(); cap.reset(); }
    if (dm != nullptr)
    {
        dm->removeAudioCallback (this);
        dm->closeAudioDevice();
        dm.reset();
    }
    name = {};
}

void SecondaryInput::push (const float* l, const float* r, int n) noexcept
{
    if (! ready.load (std::memory_order_acquire)) return;
    int s1, n1, s2, n2;
    fifo.prepareToWrite (n, s1, n1, s2, n2);  // on overflow the newest frames are dropped
    std::copy (l, l + n1, bufL.begin() + s1);
    std::copy (r, r + n1, bufR.begin() + s1);
    std::copy (l + n1, l + n1 + n2, bufL.begin() + s2);
    std::copy (r + n1, r + n1 + n2, bufR.begin() + s2);
    fifo.finishedWrite (n1 + n2);
}

void SecondaryInput::pull (float* l, float* r, int n) noexcept
{
    auto silence = [&] { std::fill (l, l + n, 0.0f); std::fill (r, r + n, 0.0f); };
    if (! ready.load (std::memory_order_acquire)) return silence();
    const int fill = fifo.getNumReady();
    if (! primed)
    {
        if (fill < target) return silence();
        primed = true;
    }
    // Same PI loop as SecondaryOutput: fill above target -> consume a little faster.
    const double err = static_cast<double> (fill - target) / target;
    integ = juce::jlimit (-0.005, 0.005, integ + err * 2e-5 * n / 128.0);
    const double ratio = baseRatio * (1.0 + juce::jlimit (-0.005, 0.005, err * 2e-3 + integ));
    const int need = static_cast<int> (std::ceil (ratio * n)) + 4;
    if (fill < need || need > static_cast<int> (scrL.size()))
    {
        silence();
        underrunCount.fetch_add (1, std::memory_order_relaxed);
        primed = false;
        return;
    }
    int s1, n1, s2, n2;
    fifo.prepareToRead (need, s1, n1, s2, n2);
    std::copy (bufL.begin() + s1, bufL.begin() + s1 + n1, scrL.begin());
    std::copy (bufL.begin() + s2, bufL.begin() + s2 + n2, scrL.begin() + n1);
    std::copy (bufR.begin() + s1, bufR.begin() + s1 + n1, scrR.begin());
    std::copy (bufR.begin() + s2, bufR.begin() + s2 + n2, scrR.begin() + n1);
    const int used = interpL.process (ratio, scrL.data(), l, n, need, 0);
    interpR.process (ratio, scrR.data(), r, n, need, 0);
    fifo.finishedRead (juce::jmin (used, n1 + n2));
}

void SecondaryInput::audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const*, int, int n,
                                                       const juce::AudioIODeviceCallbackContext&)
{
    juce::ScopedNoDenormals nd;
    if (numIn <= 0 || in[0] == nullptr) return;
    push (in[0], numIn > 1 && in[1] != nullptr ? in[1] : in[0], n);
}
