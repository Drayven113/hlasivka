#include "AudioEngine.h"
#include "I18n.h"

bool AudioEngine::isVirtualDevice (const juce::String& n)
{
    for (auto* k : { "CABLE", "Hlasivka", "VB-Audio", "Voicemeeter", "VoiceMeeter" })
        if (n.containsIgnoreCase (k)) return true;
    return false;
}

#include <cmath>

namespace
{
constexpr double kRate = 48000.0;
}

AudioEngine::AudioEngine()
{
    board.onToast = [this] (const juce::String& k, const juce::String& t) { toast (k.toRawUTF8(), t); };
    params.write (hlas::ChainParams{});
}

AudioEngine::~AudioEngine()
{
    stop();
    rec.shutdown();
}

// ---------------------------------------------------------------- devices
juce::StringArray AudioEngine::deviceTypes() const
{
    juce::StringArray s;
    for (auto* t : const_cast<juce::AudioDeviceManager&> (dm).getAvailableDeviceTypes()) s.add (t->getTypeName());
    return s;
}

juce::StringArray AudioEngine::inputNames() const
{
    auto& d = const_cast<juce::AudioDeviceManager&> (dm);
    d.getAvailableDeviceTypes();
    auto* t = d.getCurrentDeviceTypeObject();
    return t != nullptr ? t->getDeviceNames (true) : juce::StringArray();
}

juce::StringArray AudioEngine::outputNames() const
{
    auto& d = const_cast<juce::AudioDeviceManager&> (dm);
    d.getAvailableDeviceTypes();
    auto* t = d.getCurrentDeviceTypeObject();
    return t != nullptr ? t->getDeviceNames (false) : juce::StringArray();
}

juce::String AudioEngine::findCableInput (const juce::StringArray& outs)
{
    // Matches the stock name and a renamed endpoint ("Hlasivka Mic (VB-Audio Virtual Cable)"), never Cable A/B.
    for (auto& n : outs) if (n.containsIgnoreCase ("CABLE Input") && ! n.containsIgnoreCase ("CABLE-")) return n;
    for (auto& n : outs) if (n.containsIgnoreCase ("(VB-Audio Virtual Cable)") || n.containsIgnoreCase ("Hlasivka Mic")) return n;
    return {};
}

bool AudioEngine::vbCableDetected() const { return findCableInput (outputNames()).isNotEmpty(); }

juce::String AudioEngine::openMain()
{
    dm.removeAudioCallback (this);
    mainFailed = false;
    dm.getAvailableDeviceTypes();

    const juce::String wanted = cfg.lowLatency ? "Windows Audio (Low Latency Mode)" : "Windows Audio";
    if (deviceTypes().contains (wanted) && dm.getCurrentAudioDeviceType() != wanted)
        dm.setCurrentAudioDeviceType (wanted, true);
    else if (dm.getCurrentDeviceTypeObject() == nullptr && ! deviceTypes().isEmpty())
        dm.setCurrentAudioDeviceType (deviceTypes()[0], true);

    // An empty name means "no device" to JUCE, so resolve "system default" to the real default device names.
    auto defaultName = [this] (bool input)
    {
        auto* t = dm.getCurrentDeviceTypeObject();
        if (t == nullptr) return juce::String();
        t->scanForDevices();
        const auto names = t->getDeviceNames (input);
        const auto def = names[juce::jmax (0, t->getDefaultDeviceIndex (input))];
        if (! isVirtualDevice (def)) return def;
        // Windows default is a virtual cable (e.g. "Hlasivka Mic" set as default recording device): use a real one.
        for (auto& n : names) if (! isVirtualDevice (n)) return n;
        return def;
    };
    auto setup = dm.getAudioDeviceSetup();
    setup.inputDeviceName = cfg.inputDevice.isNotEmpty() ? cfg.inputDevice : defaultName (true);
    setup.outputDeviceName = cfg.monitorDevice.isNotEmpty() ? cfg.monitorDevice : defaultName (false);
    setup.sampleRate = kRate;
    setup.bufferSize = cfg.bufferSamples;
    setup.useDefaultInputChannels = false;
    setup.useDefaultOutputChannels = false;
    setup.inputChannels.clear();
    if (cfg.inputChannel < 0) setup.inputChannels.setRange (0, 2, true);
    else setup.inputChannels.setBit (cfg.inputChannel);
    setup.outputChannels.clear();
    setup.outputChannels.setRange (0, 2, true);

    auto err = dm.setAudioDeviceSetup (setup, true);
    if (err.isNotEmpty() && (cfg.inputDevice.isNotEmpty() || cfg.monitorDevice.isNotEmpty() || cfg.bufferSamples != 0))
    {
        // Retry with the system defaults so the app keeps working.
        toast ("error", T ("Vybrané zvukové zařízení se nepodařilo otevřít, zkouším výchozí. (", "The selected audio device could not be opened, trying the default. (") + err + ")");
        setup.inputDeviceName = defaultName (true); setup.outputDeviceName = defaultName (false); setup.bufferSize = 0;
        if (cfg.inputChannel >= 0) { setup.inputChannels.clear(); setup.inputChannels.setBit (0); }
        err = dm.setAudioDeviceSetup (setup, false);
    }
    if ((err.isNotEmpty() || dm.getCurrentAudioDevice() == nullptr) && cfg.lowLatency
        && dm.getCurrentAudioDeviceType() != "Windows Audio" && deviceTypes().contains ("Windows Audio"))
    {
        // Low-latency shared mode is refused by some drivers: fall back to the normal shared mode.
        dm.setCurrentAudioDeviceType ("Windows Audio", true);
        setup.inputDeviceName = defaultName (true); setup.outputDeviceName = defaultName (false); setup.bufferSize = 0;
        err = dm.setAudioDeviceSetup (setup, true);
    }
    if (err.isNotEmpty() || dm.getCurrentAudioDevice() == nullptr)
        return err.isNotEmpty() ? err : T ("nenašel jsem žádný mikrofon ani výstup", "no microphone or output found");

    if (cfg.bufferSamples == 0)  // smallest buffer the device offers
    {
        auto* dev = dm.getCurrentAudioDevice();
        auto sizes = dev->getAvailableBufferSizes();
        if (! sizes.isEmpty())
        {
            int smallest = sizes[0];
            for (int s : sizes) smallest = juce::jmin (smallest, s);
            if (smallest != dev->getCurrentBufferSizeSamples())
            {
                auto s2 = dm.getAudioDeviceSetup();
                s2.bufferSize = smallest;
                if (dm.setAudioDeviceSetup (s2, false).isNotEmpty())
                {
                    s2.bufferSize = 0;
                    dm.setAudioDeviceSetup (s2, false);  // device refused it: back to its default
                }
            }
        }
    }
    dm.addAudioCallback (this);
    return {};
}

void AudioEngine::openSecondary (bool announce)
{
    sec.close();
    secondaryActive = false;
    auto name = cfg.broadcastDevice.isNotEmpty() ? cfg.broadcastDevice : findCableInput (outputNames());
    const auto mainOut = dm.getAudioDeviceSetup().outputDeviceName;
    sameDevice = name.isNotEmpty() && name == mainOut;
    secondaryWanted = name.isNotEmpty() && ! sameDevice;
    if (name.isEmpty())
    {
        if (announce && ! noCableToastShown)
        {
            noCableToastShown = true;
            toast ("warn", T ("Virtuální mikrofon (VB-CABLE) nebyl nalezen, ostatní tě neuslyší. Nainstaluj VB-CABLE a vyber ho v nastavení.", "Virtual mic (VB-CABLE) not found, others won't hear you. Install VB-CABLE and pick it in Settings."));
        }
        return;
    }
    if (! secondaryWanted) return;
    const auto err = sec.open (name, sr, juce::jmax (maxBlock, 128));
    if (err.isNotEmpty())
    {
        if (announce) toast ("error", T ("Zařízení pro virtuální mikrofon (", "The virtual mic device (") + name + T (") se nepodařilo otevřít, zkusím to znovu za 3 s. (", ") could not be opened, retrying in 3 s. (") + err + ")");
        secondaryLostToasted = true;  // already announced; maintain() keeps retrying quietly
        return;
    }
    secondaryActive = true;
    secondaryLostToasted = false;
}

void AudioEngine::openCapture (SecondaryInput& in, const juce::String& name, std::atomic<bool>& active, bool announce, const juce::String& label)
{
    active = false;
    in.close();
    if (name.isEmpty() || ! prepared.load()) return;
    const auto err = in.open (name, sr, juce::jmax (maxBlock, 128));
    if (err.isNotEmpty())
    {
        if (announce) toast ("error", label + T (": zařízení ", ": device ") + name + T (" se nepodařilo otevřít, zkusím to znovu. (", " could not be opened, retrying. (") + err + ")");
        return;
    }
    active = true;
}

void AudioEngine::updateMixGains()
{
    auto g = [] (float db, bool mute) { return mute ? 0.0f : juce::Decibels::decibelsToGain (db, -60.0f); };
    const float cm = juce::jlimit (-1.0f, 1.0f, mix.chatMix);
    mediaG = g (mix.mediaDb, mix.mediaMute) * (cm > 0.0f ? 1.0f - cm : 1.0f);
    chatG = g (mix.chatDb, mix.chatMute) * (cm < 0.0f ? 1.0f + cm : 1.0f);
    shareG = mix.shareMedia ? juce::Decibels::decibelsToGain (juce::jlimit (-40.0f, 0.0f, mix.shareDb)) : 0.0f;
    duckG = mix.duck ? juce::Decibels::decibelsToGain (juce::jlimit (-20.0f, -3.0f, mix.duckDb)) : 1.0f;
    micG = juce::Decibels::decibelsToGain (mix.micDb, -60.0f);
    masterG = g (mix.masterDb, mix.masterMute);
}

void AudioEngine::syncChannel (Chan& ch, const juce::StringArray& want, bool announce, const juce::String& label)
{
    juce::StringArray todo (want);
    todo.removeEmptyStrings();
    todo.removeDuplicates (false);
    for (int k = 0; k < kSlots; ++k)  // free the slots whose source is no longer wanted
        if (ch.name[k].isNotEmpty() && ! todo.contains (ch.name[k]))
        {
            ch.act[k] = false; ch.in[k].close(); ch.name[k] = {};
        }
    for (int k = 0; k < kSlots; ++k) if (ch.name[k].isNotEmpty()) todo.removeString (ch.name[k]);
    for (const auto& nm : todo)
        for (int k = 0; k < kSlots; ++k)
            if (ch.name[k].isEmpty()) { ch.name[k] = nm; openCapture (ch.in[k], nm, ch.act[k], announce, label); break; }
    bool any = false;
    for (int k = 0; k < kSlots; ++k) any = any || ch.act[k].load();
    ch.any = any;
}

void AudioEngine::maintainChannel (Chan& ch, const juce::String& label)
{
    bool any = false;
    for (int k = 0; k < kSlots; ++k)
    {
        if (ch.name[k].isNotEmpty() && (ch.in[k].hasFailed() || ! ch.in[k].isOpen())) openCapture (ch.in[k], ch.name[k], ch.act[k], false, label);
        any = any || ch.act[k].load();
    }
    ch.any = any;
}

void AudioEngine::setMixer (const Mixer& m)
{
    mix = m;
    mix.mediaDb = juce::jlimit (-60.0f, 6.0f, mix.mediaDb); mix.chatDb = juce::jlimit (-60.0f, 6.0f, mix.chatDb);
    mix.micDb = juce::jlimit (-60.0f, 6.0f, mix.micDb); mix.masterDb = juce::jlimit (-60.0f, 6.0f, mix.masterDb);
    mix.chatMix = juce::jlimit (-1.0f, 1.0f, mix.chatMix);
    updateMixGains();
    eqBuf.write ({ mix.masterEq, mix.mediaEq, mix.chatEq });
    if (started)
    {
        syncChannel (media, mix.mediaSrc, true, T ("Hlavní", "Main"));
        syncChannel (chat, mix.chatSrc, true, "Chat");
    }
}

void AudioEngine::testRecord (double seconds)
{
    tState = testIdle;
    tPos = 0; tLen = 0;
    tTarget = juce::jlimit (1, static_cast<int> (tRaw.size()), static_cast<int> (seconds * sr));
    tState.store (testRecording, std::memory_order_release);
}
void AudioEngine::testPlay (bool processed)
{
    if (tLen.load() <= 0 || tState.load() == testRecording) return;
    tState = testIdle;
    tWhichProc = processed;
    tPos = 0;
    tState.store (testPlaying, std::memory_order_release);
}
void AudioEngine::testStop()
{
    if (tState.load() == testRecording) tLen = tPos.load();
    tState = testIdle;
}

void AudioEngine::start (const Config& c)
{
    cfg = c;
    noCableToastShown = false;
    sec.close();
    secondaryActive = false;
    const auto err = openMain();
    started = true;
    if (err.isNotEmpty())
        toast ("error", T ("Zvukové zařízení se nepodařilo otevřít: ", "Could not open the audio device: ") + err);
    else
    {
        if (std::abs (sr - kRate) > 1.0)
            toast ("warn", T ("Zařízení běží na ", "The device runs at ") + juce::String (juce::roundToInt (sr)) + T (" Hz místo 48 000 Hz, odšumování je vypnuté.", " Hz instead of 48 000 Hz, noise removal is off."));
    }
    openSecondary (true);
    syncChannel (media, mix.mediaSrc, true, T ("Hlavní", "Main"));
    syncChannel (chat, mix.chatSrc, true, "Chat");
}

void AudioEngine::stop()
{
    started = false;
    for (int k = 0; k < kSlots; ++k)
    {
        media.act[k] = false; chat.act[k] = false; media.in[k].close(); chat.in[k].close();
        media.name[k] = {}; chat.name[k] = {};
    }
    media.any = false; chat.any = false;
    sec.close();
    secondaryActive = false;
    dm.removeAudioCallback (this);
    dm.closeAudioDevice();
    prepared = false;
}

void AudioEngine::maintain()
{
    if (! started) return;
    if (mainFailed.load() || dm.getCurrentAudioDevice() == nullptr)
    {
        if (mainFailed.exchange (false))
            toast ("error", T ("Zvukové zařízení přestalo fungovat, zkouším ho znovu otevřít.", "The audio device stopped working, reopening it."));
        const auto err = openMain();
        if (err.isEmpty())
        {
            toast ("info", T ("Zvukové zařízení je zpět.", "The audio device is back."));
            openSecondary (false);
            syncChannel (media, mix.mediaSrc, false, T ("Hlavní", "Main"));
            syncChannel (chat, mix.chatSrc, false, "Chat");
        }
        return;
    }
    maintainChannel (media, T ("Hlavní", "Main"));
    maintainChannel (chat, "Chat");
    if (secondaryWanted && (sec.hasFailed() || ! sec.isOpen()))
    {
        if (! secondaryLostToasted)
        {
            secondaryLostToasted = true;
            toast ("error", T ("Virtuální mikrofon zmizel, zkouším se připojit znovu každé 3 s.", "The virtual mic disappeared, retrying every 3 s."));
        }
        secondaryActive = false;
        openSecondary (false);  // on success this clears secondaryLostToasted
        if (secondaryActive.load()) toast ("info", T ("Virtuální mikrofon je zpět.", "The virtual mic is back."));
    }
}

// ---------------------------------------------------------------- control
void AudioEngine::setMonitor (bool enabled, float volumeDb, int source)
{
    monitorGain = juce::Decibels::decibelsToGain (juce::jlimit (-60.0f, 0.0f, volumeDb), -60.0f);
    monitorBroadcast = source == 1;
    monitorAuto = source == 2;
    monitorOn = enabled;
}

void AudioEngine::setNoiseProfile (const std::vector<float>& p)
{
    noiseProfile = p;
    voice.denoiser().setProfile (p);  // fills the pending slot; the audio thread adopts it (see header)
}

void AudioEngine::clearNoiseProfile()
{
    noiseProfile.clear();
    voice.denoiser().clearProfile();
}

AudioEngine::Info AudioEngine::info() const
{
    Info i;
    auto& d = const_cast<juce::AudioDeviceManager&> (dm);
    auto* dev = d.getCurrentAudioDevice();
    i.running = dev != nullptr && prepared.load();
    i.deviceType = d.getCurrentAudioDeviceType();
    i.sameDevice = sameDevice;
    i.secondaryOpen = secondaryActive.load() && sec.isOpen();
    i.broadcastName = sec.deviceName();
    i.secondaryUnderruns = sec.underruns();
    for (int k = 0; k < kSlots; ++k)
    {
        i.mediaOpen = i.mediaOpen || (media.act[k].load() && media.in[k].isOpen());
        i.chatOpen = i.chatOpen || (chat.act[k].load() && chat.in[k].isOpen());
    }
    i.cpuPercent = d.getCpuUsage() * 100.0;
    i.denoiserActive = const_cast<hlas::VoiceChain&> (voice).denoiser().active();
    const double rate = dev != nullptr ? dev->getCurrentSampleRate() : sr;
    i.sampleRate = rate;
    i.chainLatencySamples = voice.latencySamples();
    if (dev != nullptr)
    {
        const auto setup = d.getAudioDeviceSetup();
        i.inputName = setup.inputDeviceName;
        i.outputName = setup.outputDeviceName;
        i.bufferSamples = dev->getCurrentBufferSizeSamples();
        i.inputLatencySamples = dev->getInputLatencyInSamples();
        i.outputLatencySamples = dev->getOutputLatencyInSamples();
        const double base = i.inputLatencySamples + i.outputLatencySamples + 2.0 * i.bufferSamples;
        const int pathLat = fullMonitor() ? i.chainLatencySamples : monitor.latencySamples();
        i.monitorLatencyMs = 1000.0 * (base + pathLat) / rate;
        const double toMix = i.inputLatencySamples + i.bufferSamples + i.chainLatencySamples;
        i.broadcastLatencyMs = 1000.0 * toMix / rate + (i.secondaryOpen ? sec.latencyMs()
                                                         : 1000.0 * (i.outputLatencySamples + i.bufferSamples) / rate);
    }
    return i;
}

AudioEngine::Levels AudioEngine::levels() const
{
    auto db = [] (float lin) { return lin > 1e-6f ? 20.0f * std::log10 (lin) : -120.0f; };
    return { db (monPeak.load()), db (bcPeak.load()), pitchHz.load(), pitchClarity.load(), db (mediaPeak.load()), db (chatPeak.load()) };
}

// ---------------------------------------------------------------- processing
void AudioEngine::prepareProcessing (double sampleRate, int block)
{
    prepared = false;
    sr = sampleRate;
    maxBlock = block;
    voice.prepare (sr, maxBlock);
    voice.reset();
    monitor.prepare (sr, maxBlock);
    monitor.reset();
    board.prepare (sr, maxBlock);
    rec.prepare (sr);
    pitch.prepare (sr);
    for (auto& ch : peq) for (auto& side : ch) side.prepare (sr, maxBlock);
    eqBuf.write ({ mix.masterEq, mix.mediaEq, mix.chatEq });
    for (auto* v : { &shareBuf, &shareTmp, &silence, &rawBuf, &bcBuf, &monBuf, &padAll, &padOnly, &medL, &medR, &chL, &chR, &vL, &vR }) v->assign (static_cast<size_t> (maxBlock), 0.0f);
    tState = testIdle; tLen = 0; tPos = 0;
    tRaw.assign (static_cast<size_t> (15.0 * sr), 0.0f);
    tProc.assign (tRaw.size(), 0.0f);
    if (! noiseProfile.empty()) voice.denoiser().setProfile (noiseProfile);
    params.write (tmpParams);  // make the next block re-apply the current params to the freshly prepared chains
    muteCur = 1.0f;
    monCur = 0.0f;
}

void AudioEngine::prepareOffline (double sampleRate, int block)
{
    prepareProcessing (sampleRate, block);
    prepared = true;
}

void AudioEngine::audioDeviceAboutToStart (juce::AudioIODevice* d)
{
    sr = d->getCurrentSampleRate();
    prepareProcessing (sr, juce::jmax (d->getCurrentBufferSizeSamples() * 2, 1024));
    activeInputs = d->getActiveInputChannels().countNumberOfSetBits();
    inputChannelMode = cfg.inputChannel;
    prepared = true;
    if (activeInputs == 0) toast ("error", T ("Vybrané vstupní zařízení nemá žádný vstupní kanál.", "The selected input device has no input channel."));
}

void AudioEngine::audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut, int n,
                                                    const juce::AudioIODeviceCallbackContext&)
{
    juce::ScopedNoDenormals nd;
    if (! prepared.load (std::memory_order_acquire) || n > maxBlock)
    {
        for (int c = 0; c < numOut; ++c) if (out[c] != nullptr) std::fill (out[c], out[c] + n, 0.0f);
        return;
    }

    const float* src = nullptr;
    if (numIn > 0 && in[0] != nullptr)
    {
        if (inputChannelMode < 0 && numIn >= 2 && in[1] != nullptr)
        {
            for (int i = 0; i < n; ++i) rawBuf[static_cast<size_t> (i)] = 0.5f * (in[0][i] + in[1][i]);
            src = rawBuf.data();
        }
        else
            src = in[0];  // only the picked channel is opened
    }
    if (src == nullptr)
    {
        std::fill (rawBuf.begin(), rawBuf.begin() + n, 0.0f);
        src = rawBuf.data();
    }
    // Media / Chat are pulled first: Media may also be shared into the virtual mic inside processChunk.
    if (eqBuf.readLatest (eqTmp)) applyEq (eqTmp);
    const bool mOn = ! sameDevice && media.any.load (std::memory_order_relaxed), cOn = ! sameDevice && chat.any.load (std::memory_order_relaxed);
    auto pullChan = [&] (Chan& ch, float* l, float* r)
    {
        std::fill (l, l + n, 0.0f); std::fill (r, r + n, 0.0f);
        for (int k = 0; k < kSlots; ++k)
            if (ch.act[k].load (std::memory_order_relaxed))
            {
                ch.in[k].pull (vL.data(), vR.data(), n);
                for (int i = 0; i < n; ++i) { l[i] += vL[static_cast<size_t> (i)]; r[i] += vR[static_cast<size_t> (i)]; }
            }
    };
    if (mOn) { pullChan (media, medL.data(), medR.data()); peq[1][0].process (medL.data(), n); peq[1][1].process (medR.data(), n); }
    if (cOn) { pullChan (chat, chL.data(), chR.data()); peq[2][0].process (chL.data(), n); peq[2][1].process (chR.data(), n); }
    // Ducking: Media drops while you speak. Voice = last block of the processed mic (gated, denoised) above -40 dBFS.
    // Attack ~25 ms, hold 0.4 s, release ~0.8 s (Auphonic / OBS sidechain values), so words never pump.
    if (mOn)
    {
        const float dg = duckG.load (std::memory_order_relaxed);
        float vp = 0.0f;
        for (int i = 0; i < n; ++i) vp = juce::jmax (vp, std::abs (bcBuf[static_cast<size_t> (i)]));
        duckHold = vp > 0.01f ? 0.4f * static_cast<float> (sr) : duckHold - static_cast<float> (n);
        const float target = (dg < 1.0f && duckHold > 0.0f) ? dg : 1.0f;
        const float k = std::exp (-1.0f / ((target < duckCur ? 0.025f : 0.8f) * static_cast<float> (sr)));
        if (duckCur != 1.0f || target != 1.0f)
            for (int i = 0; i < n; ++i)
            {
                duckCur = target + (duckCur - target) * k;
                medL[static_cast<size_t> (i)] *= duckCur; medR[static_cast<size_t> (i)] *= duckCur;
            }
    }
    const float sg = mOn ? shareG.load (std::memory_order_relaxed) : 0.0f;
    for (int i = 0; i < n; ++i) shareBuf[static_cast<size_t> (i)] = sg * 0.5f * (medL[static_cast<size_t> (i)] + medR[static_cast<size_t> (i)]);
    shareIdx = sg > 0.0f ? 0 : -1;
    processMono (src, bcBuf.data(), monBuf.data(), n);

    const float* mainOut = (sameDevice && ! monitorOn.load (std::memory_order_relaxed)) ? bcBuf.data() : monBuf.data();
    if (sameDevice && tState.load() == testPlaying) tState = testIdle;  // never play a test into the virtual mic
    if (sameDevice)  // the headphone device is the virtual mic: never mix media/chat into the broadcast
    {
        for (int c = 0; c < numOut; ++c)
            if (out[c] != nullptr) std::copy (mainOut, mainOut + n, out[c]);
        return;
    }

    // Headphone mix: own voice (monitor) + Media + Chat, through the master fader. Stereo.
    const float mg = mOn ? mediaG.load (std::memory_order_relaxed) : 0.0f, cg = cOn ? chatG.load (std::memory_order_relaxed) : 0.0f;
    const float ag = masterG.load (std::memory_order_relaxed);
    const float inv = 1.0f / static_cast<float> (n), dm_ = (mg - mediaCur) * inv, dc = (cg - chatCur) * inv, da = (ag - masterCur) * inv;
    float* L = numOut > 0 ? out[0] : nullptr;
    float* R = numOut > 1 ? out[1] : nullptr;
    float pm = 0.0f, pc = 0.0f;
    // Sound-test playback replaces the live monitor while it runs.
    if (tState.load (std::memory_order_acquire) == testPlaying)
    {
        const float* tb = tWhichProc.load() ? tProc.data() : tRaw.data();
        const int tp = tPos.load (std::memory_order_relaxed), tl = tLen.load();
        const int m = juce::jmin (n, tl - tp);
        std::fill (monBuf.begin(), monBuf.begin() + n, 0.0f);
        std::copy (tb + tp, tb + tp + juce::jmax (0, m), monBuf.begin());
        mainOut = monBuf.data();
        tPos.store (tp + juce::jmax (0, m), std::memory_order_relaxed);
        if (tp + m >= tl) tState.store (testIdle, std::memory_order_release);
    }
    for (int i = 0; i < n; ++i)
    {
        mediaCur += dm_; chatCur += dc; masterCur += da;
        const auto k = static_cast<size_t> (i);
        const float ml = mOn ? medL[k] * mediaCur : 0.0f, mr = mOn ? medR[k] * mediaCur : 0.0f;
        const float cl = cOn ? chL[k] * chatCur : 0.0f, cr = cOn ? chR[k] * chatCur : 0.0f;
        pm = juce::jmax (pm, std::abs (ml), std::abs (mr));
        pc = juce::jmax (pc, std::abs (cl), std::abs (cr));
        vL[k] = (mainOut[i] + ml + cl) * masterCur;
        vR[k] = (mainOut[i] + mr + cr) * masterCur;
    }
    peq[0][0].process (vL.data(), n); peq[0][1].process (vR.data(), n);  // headphone EQ on the whole mix
    for (int i = 0; i < n; ++i)
    {
        if (L != nullptr) L[i] = juce::jlimit (-1.0f, 1.0f, vL[static_cast<size_t> (i)]);
        if (R != nullptr) R[i] = juce::jlimit (-1.0f, 1.0f, vR[static_cast<size_t> (i)]);
    }
    for (int c = 2; c < numOut; ++c)
        if (out[c] != nullptr) std::fill (out[c], out[c] + n, 0.0f);
    const float decay = std::exp (-static_cast<float> (n) / (0.3f * static_cast<float> (sr)));
    mediaPeak.store (juce::jmax (pm, mediaPeak.load (std::memory_order_relaxed) * decay), std::memory_order_relaxed);
    chatPeak.store (juce::jmax (pc, chatPeak.load (std::memory_order_relaxed) * decay), std::memory_order_relaxed);
}

// Channel EQs (headphone master, Main, Chat): same 8-band layout as the mic EQ. Runs on the audio thread when the UI sent a change.
void AudioEngine::applyEq (const std::array<hlas::ChainParams::Eq, 3>& set) noexcept
{
    for (size_t ch = 0; ch < 3; ++ch)
        for (auto& side : peq[ch])
        {
            const auto& e = set[ch];
            side.setHpf (e.on ? e.hpfHz : 0.0f);
            side.setLowShelf ({ e.lowShelf.freq, e.lowShelf.gainDb, 0.71f, e.on });
            for (int i = 0; i < hlas::ParametricEq::kPeaks; ++i)
                side.setPeak (i, { e.bands[i].freq, e.bands[i].gainDb, e.bands[i].q, e.on && e.bands[i].on });
            side.setHighShelf ({ e.highShelf.freq, e.highShelf.gainDb, 0.71f, e.on });
        }
}

void AudioEngine::processMono (const float* in, float* bc, float* mon, int n) noexcept
{
    for (int off = 0; off < n; off += maxBlock)
        processChunk (in + off, bc + off, mon + off, juce::jmin (maxBlock, n - off));
}

void AudioEngine::processChunk (const float* in, float* bc, float* mon, int n) noexcept
{
    if (params.readLatest (tmpParams))
    {
        voice.setParams (tmpParams);
        monitor.setParams (tmpParams);
    }

    // Muted = the mic is not listened to at all: no analysis, no voice print, no replay buffer, no monitor.
    // (The 5 ms broadcast ramp below still fades out whatever the chain's tail holds.)
    if (muted.load (std::memory_order_relaxed)) in = silence.data();

    rec.pushRaw (in, n);
    pitch.push (in, n);
    if (const auto p = pitch.latest(); p.valid) { pitchHz.store (p.hz, std::memory_order_relaxed); pitchClarity.store (p.clarity, std::memory_order_relaxed); }
    else { pitchHz.store (0.0f, std::memory_order_relaxed); pitchClarity.store (p.clarity, std::memory_order_relaxed); }

    const bool monEnabled = monitorOn.load (std::memory_order_relaxed);
    const bool monBc = fullMonitor();

    // monitor path (direct)
    if (monEnabled && ! monBc)
    {
        std::copy (in, in + n, mon);
        monitor.process (mon, n);
    }

    // broadcast path
    std::copy (in, in + n, bc);
    voice.process (bc, n);

    const bool open = ! muted.load (std::memory_order_relaxed)
                      && (! pttEnabled.load (std::memory_order_relaxed) || pttDown.load (std::memory_order_relaxed));
    const float step = static_cast<float> (1.0 / (0.005 * sr));  // 5 ms mute ramp
    const float tgt = open ? 1.0f : 0.0f;
    const float mic = micG.load (std::memory_order_relaxed), dmic = (mic - micCur) / static_cast<float> (n);
    for (int i = 0; i < n; ++i)
    {
        muteCur += juce::jlimit (-step, step, tgt - muteCur);
        micCur += dmic;
        bc[i] *= muteCur * micCur;  // mixer "Mic" fader = your level in the broadcast
    }

    board.process (bc, padAll.data(), padOnly.data(), n);
    for (int i = 0; i < n; ++i) bc[i] = juce::jlimit (-1.0f, 1.0f, bc[i]);

    rec.pushBroadcast (bc, n);
    if (tState.load (std::memory_order_acquire) == testRecording)
    {
        const int p0 = tPos.load (std::memory_order_relaxed), m = juce::jmax (0, juce::jmin (n, tTarget.load() - p0));
        std::copy (in, in + m, tRaw.begin() + p0);
        std::copy (bc, bc + m, tProc.begin() + p0);
        tPos.store (p0 + m, std::memory_order_relaxed);
        if (p0 + m >= tTarget.load()) { tLen.store (p0 + m); tState.store (testIdle, std::memory_order_release); }
    }
    if (secondaryActive.load (std::memory_order_relaxed))
    {
        if (shareIdx >= 0)  // Media shared into the mic: only the virtual mic gets it, not your monitor / recordings
        {
            for (int i = 0; i < n; ++i)
                shareTmp[static_cast<size_t> (i)] = juce::jlimit (-1.0f, 1.0f, bc[i] + shareBuf[static_cast<size_t> (shareIdx + i)]);
            sec.push (shareTmp.data(), n);
        }
        else
            sec.push (bc, n);
    }
    if (shareIdx >= 0) shareIdx += n;

    // monitor mix + volume
    const float mg = monEnabled ? monitorGain.load (std::memory_order_relaxed) : 0.0f;
    const float mstep = (mg - monCur) / static_cast<float> (n);
    float mp = 0.0f, bp = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        float x;
        if (monEnabled) x = monBc ? bc[i] + padOnly[static_cast<size_t> (i)] : mon[i] + padAll[static_cast<size_t> (i)];
        else x = 0.0f;
        monCur += mstep;
        mon[i] = juce::jlimit (-1.0f, 1.0f, x * monCur);
        mp = juce::jmax (mp, std::abs (mon[i]));
        bp = juce::jmax (bp, std::abs (bc[i]));
    }
    const float decay = std::exp (-static_cast<float> (n) / (0.3f * static_cast<float> (sr)));
    monPeak.store (juce::jmax (mp, monPeak.load (std::memory_order_relaxed) * decay), std::memory_order_relaxed);
    bcPeak.store (juce::jmax (bp, bcPeak.load (std::memory_order_relaxed) * decay), std::memory_order_relaxed);
}
