#include "Soundboard.h"
#include "I18n.h"

#include <cmath>

#include <juce_events/juce_events.h>

Soundboard::Soundboard()
{
    for (auto& c : cmds) c.store (0);
}

Soundboard::~Soundboard()
{
    alive->store (false);
    loader.removeAllJobs (true, 5000);
}

void Soundboard::prepare (double sampleRate, int maxBlock)
{
    sr = sampleRate;
    padB.assign (static_cast<size_t> (maxBlock), 0.0f);
    padM = padB;
    padMo = padB;
    atkCoef = std::exp (-1.0f / (0.050f * static_cast<float> (sr)));  // 50 ms attack
    relCoef = std::exp (-1.0f / (0.300f * static_cast<float> (sr)));  // 300 ms release
    for (auto& v : voices) v = {};
    env = 1.0f;
}

std::unique_ptr<PadAudio> Soundboard::decode (const juce::File& f, double sampleRate, juce::String& errorCs)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr || r->lengthInSamples <= 0 || r->numChannels == 0 || r->sampleRate <= 0)
    {
        errorCs = T ("Soubor se nepodařilo načíst: ", "Could not load the file: ") + f.getFileName();
        return nullptr;
    }
    const auto n = static_cast<int> (juce::jmin<juce::int64> (r->lengthInSamples, static_cast<juce::int64> (r->sampleRate * 120.0)));
    juce::AudioBuffer<float> buf (static_cast<int> (r->numChannels), n);
    r->read (&buf, 0, n, 0, true, true);
    std::vector<float> mono (static_cast<size_t> (n), 0.0f);
    for (int c = 0; c < buf.getNumChannels(); ++c)
        for (int i = 0; i < n; ++i) mono[static_cast<size_t> (i)] += buf.getSample (c, i) / static_cast<float> (buf.getNumChannels());

    auto out = std::make_unique<PadAudio>();
    if (std::abs (r->sampleRate - sampleRate) < 0.5)
        out->data = std::move (mono);
    else
    {
        const double ratio = r->sampleRate / sampleRate;  // input samples per output sample
        out->data.assign (static_cast<size_t> (std::ceil (n / ratio)), 0.0f);
        juce::LagrangeInterpolator li;
        li.process (ratio, mono.data(), out->data.data(), static_cast<int> (out->data.size()), n, 0);
    }
    return out;
}

int Soundboard::findSlot (const juce::String& id) const
{
    for (int i = 0; i < kMaxPads; ++i)
        if (slots[static_cast<size_t> (i)].used && slots[static_cast<size_t> (i)].cfg.id == id) return i;
    return -1;
}

void Soundboard::publishRt (Slot& s)
{
    const auto& c = s.cfg;
    s.gain.store (juce::Decibels::decibelsToGain (c.gainDb), std::memory_order_relaxed);
    s.flags.store ((c.toBroadcast ? 1 : 0) | (c.toMonitor ? 2 : 0) | (c.loop ? 4 : 0), std::memory_order_relaxed);
    s.start.store (static_cast<int> (c.trimStartS * sr), std::memory_order_relaxed);
    s.end.store (c.trimEndS > 0.0 ? static_cast<int> (c.trimEndS * sr) : 0, std::memory_order_relaxed);
}

void Soundboard::install (int idx, const juce::String& id, std::unique_ptr<PadAudio> a)
{
    auto& s = slots[static_cast<size_t> (idx)];
    if (! s.used || s.cfg.id != id) return;  // removed while loading
    const auto* old = s.audio.exchange (a.release(), std::memory_order_acq_rel);
    if (old != nullptr) retired.push_back ({ std::unique_ptr<const PadAudio> (old), juce::Time::getMillisecondCounter() });
}

juce::String Soundboard::add (PadConfig cfg, bool sync, juce::String& errorCs)
{
    int idx = -1;
    for (int i = 0; i < kMaxPads && idx < 0; ++i) if (! slots[static_cast<size_t> (i)].used) idx = i;
    if (idx < 0)
    {
        errorCs = T ("Zvuková tabule je plná (24 padů).", "The soundboard is full (24 pads).");
        return {};
    }
    if (cfg.id.isEmpty()) cfg.id = juce::Uuid().toString().substring (0, 8);
    if (cfg.name.isEmpty()) cfg.name = juce::File (cfg.file).getFileNameWithoutExtension();

    if (sync)
    {
        auto a = decode (juce::File (cfg.file), sr, errorCs);
        if (a == nullptr) return {};
        auto& s = slots[static_cast<size_t> (idx)];
        s.cfg = cfg; s.used = true;
        publishRt (s);
        install (idx, cfg.id, std::move (a));
        return cfg.id;
    }

    auto& s = slots[static_cast<size_t> (idx)];
    s.cfg = cfg; s.used = true;
    publishRt (s);
    const auto id = cfg.id;
    const auto file = juce::File (cfg.file);
    const auto rate = sr;
    auto flag = alive;
    loader.addJob ([this, flag, idx, id, file, rate]
    {
        juce::String err;
        std::shared_ptr<PadAudio> a (decode (file, rate, err).release());
        juce::MessageManager::callAsync ([this, flag, idx, id, a, err]
        {
            if (! flag->load()) return;
            if (a == nullptr)
            {
                if (onToast) onToast ("error", err);
                remove (id);
                if (onChanged) onChanged();
                return;
            }
            auto copy = std::make_unique<PadAudio> (*a);
            install (idx, id, std::move (copy));
        });
    });
    return cfg.id;
}

bool Soundboard::update (const PadConfig& c)
{
    const int i = findSlot (c.id);
    if (i < 0) return false;
    auto& s = slots[static_cast<size_t> (i)];
    const auto file = s.cfg.file;
    s.cfg = c;
    s.cfg.file = file;
    publishRt (s);
    return true;
}

bool Soundboard::remove (const juce::String& id)
{
    const int i = findSlot (id);
    if (i < 0) return false;
    auto& s = slots[static_cast<size_t> (i)];
    s.used = false;
    s.flags.store (0, std::memory_order_relaxed);
    if (const auto* old = s.audio.exchange (nullptr, std::memory_order_acq_rel))
        retired.push_back ({ std::unique_ptr<const PadAudio> (old), juce::Time::getMillisecondCounter() });
    return true;
}

std::vector<PadConfig> Soundboard::pads() const
{
    std::vector<PadConfig> v;
    for (auto& s : slots) if (s.used) v.push_back (s.cfg);
    return v;
}

std::vector<juce::String> Soundboard::playingIds() const
{
    std::vector<juce::String> v;
    const auto m = playingMask.load (std::memory_order_relaxed);
    for (int i = 0; i < kMaxPads; ++i)
        if ((m >> i) & 1u && slots[static_cast<size_t> (i)].used) v.push_back (slots[static_cast<size_t> (i)].cfg.id);
    return v;
}

void Soundboard::purgeRetired()
{
    // The audio thread drops a voice within one block once its slot pointer changed, so 500 ms is ample.
    const auto now = juce::Time::getMillisecondCounter();
    std::erase_if (retired, [now] (const Retired& r) { return now - r.atMs > 500; });
}

bool Soundboard::play (const juce::String& id)
{
    const int i = findSlot (id);
    if (i < 0) return false;
    const auto w = cmdW.load (std::memory_order_relaxed);
    if (w - cmdR.load (std::memory_order_acquire) >= static_cast<unsigned> (kCmd)) return false;
    cmds[w % kCmd].store (i, std::memory_order_relaxed);
    cmdW.store (w + 1, std::memory_order_release);
    return true;
}

void Soundboard::stopAll()
{
    const auto w = cmdW.load (std::memory_order_relaxed);
    if (w - cmdR.load (std::memory_order_acquire) >= static_cast<unsigned> (kCmd)) return;
    cmds[w % kCmd].store (-1, std::memory_order_relaxed);
    cmdW.store (w + 1, std::memory_order_release);
}

void Soundboard::startVoice (int slot) noexcept
{
    auto& s = slots[static_cast<size_t> (slot)];
    const auto* a = s.audio.load (std::memory_order_acquire);
    if (a == nullptr || a->data.empty()) return;
    if (s.flags.load (std::memory_order_relaxed) & 4)  // looping pad: second press stops it
        for (auto& v : voices)
            if (v.active && v.slot == slot) { v.active = false; return; }
    Voice* pick = nullptr;
    int oldest = -1;
    for (auto& v : voices)
    {
        if (! v.active) { pick = &v; break; }
        if (v.pos > oldest) { oldest = v.pos; pick = &v; }  // steal the voice that has played longest
    }
    pick->active = true; pick->slot = slot; pick->audio = a;
    pick->pos = juce::jlimit (0, static_cast<int> (a->data.size()) - 1, s.start.load (std::memory_order_relaxed));
}

void Soundboard::process (float* voice, float* monAll, float* monOnly, int n) noexcept
{
    for (auto r = cmdR.load (std::memory_order_relaxed); r != cmdW.load (std::memory_order_acquire); ++r)
    {
        const int c = cmds[r % kCmd].load (std::memory_order_relaxed);
        if (c < 0) for (auto& v : voices) v.active = false;
        else startVoice (c);
        cmdR.store (r + 1, std::memory_order_release);
    }

    float* b = padB.data();
    for (int i = 0; i < n; ++i) { b[i] = 0.0f; monAll[i] = 0.0f; monOnly[i] = 0.0f; }

    bool anyB = false;
    unsigned mask = 0;
    for (auto& v : voices)
    {
        if (! v.active) continue;
        auto& s = slots[static_cast<size_t> (v.slot)];
        if (s.audio.load (std::memory_order_acquire) != v.audio) { v.active = false; continue; }  // replaced / removed
        const int fl = s.flags.load (std::memory_order_relaxed);
        const float g = s.gain.load (std::memory_order_relaxed);
        const int size = static_cast<int> (v.audio->data.size());
        int end = s.end.load (std::memory_order_relaxed);
        end = (end <= 0 || end > size) ? size : end;
        const int start = juce::jmin (s.start.load (std::memory_order_relaxed), end - 1);
        const float* d = v.audio->data.data();
        for (int i = 0; i < n; ++i)
        {
            if (v.pos >= end)
            {
                if (! (fl & 4)) { v.active = false; break; }
                v.pos = start;
            }
            const float x = d[v.pos++] * g;
            if (fl & 1) b[i] += x;
            if (fl & 2) monAll[i] += x;
            if ((fl & 3) == 2) monOnly[i] += x;
        }
        if (v.active)
        {
            mask |= 1u << v.slot;
            anyB = anyB || (fl & 1);
        }
    }
    playingMask.store (mask, std::memory_order_relaxed);
    duckActive.store (anyB, std::memory_order_relaxed);

    const float target = anyB ? duckLin.load (std::memory_order_relaxed) : 1.0f;
    for (int i = 0; i < n; ++i)
    {
        const float c = target < env ? atkCoef : relCoef;
        env = target + c * (env - target);
        voice[i] = voice[i] * env + b[i];
    }
}
