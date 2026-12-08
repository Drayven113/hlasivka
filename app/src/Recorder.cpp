#include "Recorder.h"
#include "I18n.h"

namespace
{
constexpr int kFifoSize = 1 << 18;  // ~5.4 s at 48 kHz
}

void Recorder::prepare (double sampleRate)
{
    shutdown();
    sr = sampleRate;
    rawFifo.f.setTotalSize (kFifoSize);
    bcFifo.f.setTotalSize (kFifoSize);
    rawBuf.assign (kFifoSize, 0.0f);
    bcBuf.assign (kFifoSize, 0.0f);
    scratch.assign (16384, 0.0f);
    {
        const juce::ScopedLock sl (lock);
        ring.assign (static_cast<size_t> (kReplaySeconds * sr), 0.0f);
        ringPos = ringFilled = 0;
        capture.clear();
    }
    capturing_ = false;
    startThread (juce::Thread::Priority::normal);
}

void Recorder::shutdown() { stopThread (2000); }

void Recorder::push (Fifo& fifo, std::vector<float>& buf, const float* x, int n) noexcept
{
    int s1, n1, s2, n2;
    fifo.f.prepareToWrite (n, s1, n1, s2, n2);  // drops what does not fit (worker stalled)
    if (n1 > 0) std::copy (x, x + n1, buf.begin() + s1);
    if (n2 > 0) std::copy (x + n1, x + n1 + n2, buf.begin() + s2);
    fifo.f.finishedWrite (n1 + n2);
}

void Recorder::pull (Fifo& fifo, std::vector<float>& buf, std::vector<float>& tmp, bool toCapture)
{
    for (;;)
    {
        const int ready = juce::jmin (fifo.f.getNumReady(), static_cast<int> (tmp.size()));
        if (ready <= 0) return;
        int s1, n1, s2, n2;
        fifo.f.prepareToRead (ready, s1, n1, s2, n2);
        std::copy (buf.begin() + s1, buf.begin() + s1 + n1, tmp.begin());
        std::copy (buf.begin() + s2, buf.begin() + s2 + n2, tmp.begin() + n1);
        fifo.f.finishedRead (n1 + n2);

        const juce::ScopedLock sl (lock);
        if (toCapture)
        {
            if (capturing_.load())
            {
                const auto cap = static_cast<size_t> (kMaxCaptureSeconds * sr);
                const auto room = capture.size() < cap ? cap - capture.size() : 0;
                const auto take = juce::jmin (room, static_cast<size_t> (ready));
                capture.insert (capture.end(), tmp.begin(), tmp.begin() + static_cast<std::ptrdiff_t> (take));
                capturedSamples.store (capture.size());
            }
        }
        else
        {
            for (int i = 0; i < ready; ++i)
            {
                ring[ringPos] = tmp[static_cast<size_t> (i)];
                if (++ringPos == ring.size()) ringPos = 0;
            }
            ringFilled = juce::jmin (ring.size(), ringFilled + static_cast<size_t> (ready));
        }
    }
}

void Recorder::drain()
{
    const juce::ScopedLock dl (drainLock);  // the FIFOs have one consumer at a time (worker or message thread)
    pull (rawFifo, rawBuf, scratch, true);
    pull (bcFifo, bcBuf, scratch, false);
}

void Recorder::run()
{
    while (! threadShouldExit())
    {
        drain();
        wait (10);
    }
}

void Recorder::beginCapture()
{
    drain();
    const juce::ScopedLock sl (lock);
    capture.clear();
    capture.reserve (static_cast<size_t> (kMaxCaptureSeconds * sr));
    capturedSamples = 0;
    capturing_ = true;
}

std::vector<float> Recorder::endCapture()
{
    wait (30);  // let the worker pick up the tail
    drain();
    const juce::ScopedLock sl (lock);
    capturing_ = false;
    std::vector<float> out;
    out.swap (capture);
    return out;
}

bool Recorder::saveReplay (const juce::File& wav, juce::String& errorCs)
{
    drain();
    std::vector<float> data;
    {
        const juce::ScopedLock sl (lock);
        data.resize (ringFilled);
        const auto start = (ringPos + ring.size() - ringFilled) % ring.size();
        for (size_t i = 0; i < ringFilled; ++i) data[i] = ring[(start + i) % ring.size()];
    }
    if (data.empty())
    {
        errorCs = T ("Zatím není co uložit, záznam je prázdný.", "Nothing to save yet, the recording is empty.");
        return false;
    }
    wav.getParentDirectory().createDirectory();
    wav.deleteFile();
    std::unique_ptr<juce::OutputStream> os (wav.createOutputStream());
    juce::WavAudioFormat fmt;
    std::unique_ptr<juce::AudioFormatWriter> w = os ? fmt.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (sr)
                                                                                .withNumChannels (1).withBitsPerSample (24))
                                                    : nullptr;
    if (w == nullptr)
    {
        errorCs = T ("Soubor se nepodařilo vytvořit: ", "Could not create the file: ") + wav.getFullPathName();
        return false;
    }
    const float* ch[1] = { data.data() };
    const bool ok = w->writeFromFloatArrays (ch, 1, static_cast<int> (data.size()));
    w.reset();
    if (! ok) errorCs = T ("Zápis souboru selhal.", "Writing the file failed.");
    return ok;
}
