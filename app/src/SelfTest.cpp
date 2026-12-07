#include "SecondaryInput.h"
#include "GlobalHotkeys.h"
#include "SelfTest.h"

#include <cmath>
#include <cstdio>

#include <hlas/dsp/spectral_noise_reducer.h>

#include "AudioEngine.h"
#include "Bridge.h"
#include "Soundboard.h"
#include "Storage.h"

namespace
{
int fails = 0, checks = 0;
#define CHECK(c) do { ++checks; if (! (c)) { ++fails; std::fprintf (stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
#define SECTION(n) std::fprintf (stderr, "[selftest] %s\n", n)

using juce::var;
constexpr double kSr = 48000.0;

void writeWav (const juce::File& f, const std::vector<float>& x, double sr)
{
    f.deleteFile();
    std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
    juce::WavAudioFormat fmt;
    auto w = fmt.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (1).withBitsPerSample (16));
    const float* ch[1] = { x.data() };
    w->writeFromFloatArrays (ch, 1, static_cast<int> (x.size()));
}
std::vector<float> sine (double hz, double amp, double seconds, double sr)
{
    std::vector<float> v (static_cast<size_t> (seconds * sr));
    for (size_t i = 0; i < v.size(); ++i) v[i] = static_cast<float> (amp * std::sin (2.0 * juce::MathConstants<double>::pi * hz * static_cast<double> (i) / sr));
    return v;
}
// Speech-like test signal: voiced harmonics at 150 Hz with a syllable envelope plus a little noise.
std::vector<float> speechLike (double seconds)
{
    std::vector<float> v (static_cast<size_t> (seconds * kSr));
    juce::Random rnd (7);
    for (size_t i = 0; i < v.size(); ++i)
    {
        const double t = static_cast<double> (i) / kSr;
        const double env = 0.5 + 0.5 * std::sin (2.0 * juce::MathConstants<double>::pi * 3.0 * t);
        double s = 0;
        for (int h = 1; h <= 12; ++h) s += std::sin (2.0 * juce::MathConstants<double>::pi * 150.0 * h * t) / h;
        v[i] = static_cast<float> (0.25 * env * s + 0.0005 * (rnd.nextFloat() - 0.5f));
    }
    return v;
}
float rms (const float* x, size_t n)
{
    double s = 0; for (size_t i = 0; i < n; ++i) s += double (x[i]) * x[i];
    return n ? static_cast<float> (std::sqrt (s / double (n))) : 0.0f;
}
float peak (const float* x, size_t n) { float p = 0; for (size_t i = 0; i < n; ++i) p = std::max (p, std::abs (x[i])); return p; }
bool finite (const std::vector<float>& v) { for (float x : v) if (! std::isfinite (x)) return false; return true; }

// Renders `in` through the engine in odd block sizes.
void render (AudioEngine& e, const std::vector<float>& in, std::vector<float>& bc, std::vector<float>& mon)
{
    bc.assign (in.size(), 0.0f); mon.assign (in.size(), 0.0f);
    juce::Random rnd (3);
    for (size_t pos = 0; pos < in.size();)
    {
        const size_t n = std::min<size_t> (in.size() - pos, 1 + static_cast<size_t> (rnd.nextInt (777)));
        e.processMono (in.data() + pos, bc.data() + pos, mon.data() + pos, static_cast<int> (n));
        pos += n;
        if ((pos & 0x7fff) < 800) e.recorder().drainNow();
    }
    e.recorder().drainNow();
}

var runCall (Bridge& b, const char* method, const var& args = var())
{
    var result; bool done = false;
    b.call (method, args, [&] (const var& v) { result = v; done = true; });
    for (int i = 0; i < 400 && ! done; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    if (! done) { ++fails; std::fprintf (stderr, "FAIL timeout in %s\n", method); }
    return result;
}
var obj (std::initializer_list<std::pair<const char*, var>> kv)
{
    auto* o = new juce::DynamicObject();
    for (auto& p : kv) o->setProperty (p.first, p.second);
    return var (o);
}
juce::String u8s (const char* s) { return juce::String::fromUTF8 (s); }
bool ok (const var& v) { return v.hasProperty ("ok") && static_cast<bool> (v["ok"]); }

// ---------------------------------------------------------------- Storage
void testStorage (const juce::File& root)
{
    SECTION ("storage");
    Storage st (root.getChildFile ("storage"));
    CHECK (st.ensureDefaultProfiles());
    CHECK (! st.ensureDefaultProfiles());
    auto list = st.listProfiles();
    CHECK (list.size() == 3);

    StoredProfile sp = list[0];
    sp.profile.params.eq.hpfHz = 123.0f;
    sp.profile.params.comp.ratio = 4.5f;
    sp.noiseProfile = { 0.5f, 1.25f, 3.0e-7f, 100.0f };
    sp.id = st.uniqueIdForName ("Můj test");
    CHECK (st.saveProfile (sp));
    StoredProfile back;
    CHECK (st.loadProfile (sp.id, back));
    CHECK (back.profile.params == sp.profile.params);
    CHECK (back.noiseProfile == sp.noiseProfile);
    CHECK (st.uniqueIdForName ("Můj test") != sp.id);
    CHECK (st.profilesDir().findChildFiles (juce::File::findFiles, false, "*.tmp*").isEmpty());
    CHECK (st.listProfiles().size() == 4);
    CHECK (st.deleteProfile (sp.id) && st.listProfiles().size() == 3);

    AppSettings s;
    s.inputDevice = "Mikrofon"; s.inputChannel = 1; s.lowLatency = true; s.monitorEnabled = true; s.monitorVolumeDb = -12.0f;
    s.monitorSource = "broadcast"; s.duckDb = -10.0f; s.firstRun = false; s.currentProfileId = "Zpěv";
    CHECK (st.saveSettings (s));
    const auto s2 = st.loadSettings();
    CHECK (toJsonText (s.toVar()) == toJsonText (s2.toVar()));
    CHECK (AppSettings().monitorEnabled == false);  // monitor OFF by default
    CHECK (st.loadSettings().inputDevice == "Mikrofon");

    PadConfig p; p.id = "a1"; p.name = "Bubák"; p.file = "x.wav"; p.gainDb = -3; p.toMonitor = true; p.loop = true; p.hotkey = "F5"; p.trimEndS = 1.5;
    CHECK (st.savePads ({ p }));
    auto pads = st.loadPads();
    CHECK (pads.size() == 1 && toJsonText (pads[0].toVar()) == toJsonText (p.toVar()));

    hlas::coach::SessionRecord r; r.exercise = "S3"; r.dateIso = Storage::nowIso().toStdString(); r.score = 77; r.targetMidi = 57;
    CHECK (st.saveHistory ({ r }));
    const auto h = st.loadHistory();
    CHECK (h.size() == 1 && h[0].exercise == "S3" && std::abs (h[0].score - 77) < 1e-9);
    hlas::coach::PersonalBests pb; pb.bestPitchScore = 88;
    CHECK (st.saveBests (pb) && std::abs (st.loadBests().bestPitchScore - 88) < 1e-9);
    hlas::coach::SpeakingStats bs; bs.ok = true; bs.medianHz = 120; bs.sdSemitones = 2; bs.rangeSemitones = 8;
    CHECK (st.saveBaseline (bs) && st.loadBaseline().ok && std::abs (st.loadBaseline().medianHz - 120) < 1e-9);
    CHECK (Storage::nowIso().length() == 20 && Storage::nowIso().endsWith ("Z"));
}

// ---------------------------------------------------------------- Soundboard
void testSoundboard (const juce::File& root)
{
    SECTION ("soundboard");
    auto dir = root.getChildFile ("sb"); dir.createDirectory();
    const auto tone = dir.getChildFile ("tone.wav"), silent = dir.getChildFile ("silent.wav"), tone10 = dir.getChildFile ("tone10.wav");
    writeWav (tone, sine (440, 0.5, 0.5, 44100.0), 44100.0);   // resampled to 48 kHz on load
    writeWav (silent, std::vector<float> (48000, 0.0f), 48000.0);
    writeWav (tone10, sine (440, 0.1, 2.0, 48000.0), 48000.0);

    auto cfgFor = [] (const juce::File& f, bool b, bool m) { PadConfig c; c.file = f.getFullPathName(); c.toBroadcast = b; c.toMonitor = m; return c; };
    auto run = [] (Soundboard& sb, std::vector<float>& voice, std::vector<float>& mAll, std::vector<float>& mOnly, size_t from, size_t to)
    {
        for (size_t i = from; i < to; i += 128) sb.process (voice.data() + i, mAll.data() + i, mOnly.data() + i, static_cast<int> (std::min<size_t> (128, to - i)));
    };
    juce::String err;

    { // length, resampling, peak
        Soundboard sb; sb.prepare (kSr, 512);
        const auto id = sb.add (cfgFor (tone, true, false), true, err);
        CHECK (id.isNotEmpty());
        sb.play (id);
        const size_t total = 48000;
        std::vector<float> v (total, 0.0f), a (total), o (total);
        run (sb, v, a, o, 0, total);
        size_t last = 0; for (size_t i = 0; i < total; ++i) if (std::abs (v[i]) > 1e-6f) last = i;
        CHECK (std::abs (static_cast<int> (last) - 24000) < 200);  // 0.5 s at 48 kHz
        CHECK (std::abs (peak (v.data(), total) - 0.5f) < 0.03f);
        CHECK (sb.playingIds().empty());
    }
    { // ducking: -8 dB with 50 ms attack / 300 ms release
        Soundboard sb; sb.prepare (kSr, 512); sb.setDuckDb (-8.0f);
        const auto id = sb.add (cfgFor (silent, true, false), true, err);
        const size_t total = 48000 * 4;
        std::vector<float> v (total, 0.5f), a (total), o (total);
        run (sb, v, a, o, 0, 24000);  // half a second before: untouched
        CHECK (std::abs (v[23000] - 0.5f) < 1e-5f);
        sb.play (id);
        run (sb, v, a, o, 24000, total);
        const float g = std::pow (10.0f, -8.0f / 20.0f);
        CHECK (v[24000 + 2400] / 0.5f < 0.75f && v[24000 + 2400] / 0.5f > 0.45f);   // ~50 ms into the attack
        CHECK (std::abs (v[24000 + 21000] / 0.5f - g) < 0.02f);                   // fully ducked while playing
        CHECK (std::abs (v[total - 1] / 0.5f - 1.0f) < 0.02f);                    // recovered 2.5 s after the pad ended
    }
    { // monitor-only pad: no ducking, not in the broadcast voice
        Soundboard sb; sb.prepare (kSr, 512);
        const auto id = sb.add (cfgFor (tone10, false, true), true, err);
        sb.play (id);
        std::vector<float> v (4800, 0.5f), a (4800), o (4800);
        run (sb, v, a, o, 0, 4800);
        CHECK (std::abs (v[4799] - 0.5f) < 1e-5f);
        CHECK (peak (a.data(), 4800) > 0.09f && peak (o.data(), 4800) > 0.09f);
    }
    { // 8 voices max, stop all, loop toggle, trim, remove while playing, 24 pad cap
        Soundboard sb; sb.prepare (kSr, 512);
        const auto id = sb.add (cfgFor (tone10, true, false), true, err);
        for (int i = 0; i < 12; ++i) sb.play (id);
        std::vector<float> v (512, 0.0f), a (512), o (512);
        run (sb, v, a, o, 0, 512);
        CHECK (sb.activeVoiceCount() == 8);
        const float pk = peak (v.data(), 512);
        CHECK (pk > 0.75f && pk < 0.85f);
        sb.stopAll();
        std::fill (v.begin(), v.end(), 0.0f);
        run (sb, v, a, o, 0, 512);
        CHECK (peak (v.data(), 512) < 1e-6f && sb.activeVoiceCount() == 0);

        PadConfig lc = cfgFor (tone10, true, false); lc.loop = true; lc.trimStartS = 0.0; lc.trimEndS = 0.1;
        const auto lid = sb.add (lc, true, err);
        sb.play (lid);
        std::vector<float> lv (48000, 0.0f), la (48000), lo (48000);
        run (sb, lv, la, lo, 0, 48000);
        CHECK (sb.activeVoiceCount() == 1 && rms (lv.data() + 40000, 8000) > 0.05f);  // still looping after 1 s
        sb.play (lid);                                                                   // toggle off
        run (sb, lv, la, lo, 0, 512);
        CHECK (sb.activeVoiceCount() == 0);

        PadConfig tc = cfgFor (tone10, true, false); tc.trimStartS = 0.25; tc.trimEndS = 0.35;
        const auto tid = sb.add (tc, true, err);
        sb.play (tid);
        std::vector<float> tv (24000, 0.0f), ta (24000), to (24000);
        run (sb, tv, ta, to, 0, 24000);
        size_t lastNz = 0; for (size_t i = 0; i < tv.size(); ++i) if (std::abs (tv[i]) > 1e-6f) lastNz = i;
        CHECK (std::abs (static_cast<int> (lastNz) - 4800) < 100);

        sb.play (lid); run (sb, lv, la, lo, 0, 512);
        CHECK (sb.remove (lid));
        run (sb, lv, la, lo, 0, 512);  // voice must be dropped, no crash
        CHECK (sb.activeVoiceCount() == 0);
        juce::Thread::sleep (600);
        sb.purgeRetired();

        int added = 0;
        Soundboard full; full.prepare (kSr, 512);
        for (int i = 0; i < 26; ++i) if (full.add (cfgFor (tone10, true, false), true, err).isNotEmpty()) ++added;
        CHECK (added == 24);
        PadConfig bad = cfgFor (dir.getChildFile ("missing.wav"), true, false);
        Soundboard s2; s2.prepare (kSr, 512);
        CHECK (s2.add (bad, true, err).isEmpty() && err.isNotEmpty());
    }
}

// ---------------------------------------------------------------- Engine offline
void testEngine (const juce::File& root)
{
    SECTION ("engine offline render");
    AudioEngine e;
    e.prepareOffline (kSr, 1024);
    e.setParams (hlas::ChainParams{});

    const auto wav = root.getChildFile ("speech.wav");
    writeWav (wav, speechLike (4.0), kSr);
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (wav));
    CHECK (rd != nullptr);
    std::vector<float> in (static_cast<size_t> (rd->lengthInSamples));
    { juce::AudioBuffer<float> b (1, static_cast<int> (in.size())); rd->read (&b, 0, static_cast<int> (in.size()), 0, true, true);
      std::copy (b.getReadPointer (0), b.getReadPointer (0) + in.size(), in.begin()); }

    std::vector<float> bc, mon;
    e.recorder().beginCapture();
    render (e, in, bc, mon);
    CHECK (finite (bc) && finite (mon));
    CHECK (peak (bc.data(), bc.size()) <= 1.0f);
    CHECK (rms (bc.data() + 48000, 96000) > 0.01f);                       // not silent
    CHECK (peak (mon.data(), mon.size()) < 1e-9f);                       // monitor off by default
    CHECK (e.info().chainLatencySamples > 0 && e.info().denoiserActive);  // RNNoise active at 48 kHz
    auto cap = e.recorder().endCapture();
    CHECK (cap.size() == in.size() && std::equal (cap.begin(), cap.begin() + 1000, in.begin()));  // raw tap == input

    juce::String err;
    const auto rp = root.getChildFile ("replay.wav");
    CHECK (e.recorder().saveReplay (rp, err));
    std::unique_ptr<juce::AudioFormatReader> rr (fm.createReaderFor (rp));
    CHECK (rr != nullptr && rr->bitsPerSample == 24 && std::abs (rr->sampleRate - 48000.0) < 1 && rr->lengthInSamples == static_cast<juce::int64> (in.size()));

    // monitor: direct and broadcast source
    e.setMonitor (true, -6.0f, false);
    render (e, in, bc, mon);
    CHECK (rms (mon.data() + 48000, 96000) > 0.01f);
    e.setMonitor (true, -6.0f, true);
    render (e, in, bc, mon);
    bool match = true;
    for (size_t i = 100000; i < 100500; ++i) match = match && std::abs (mon[i] - bc[i] * 0.5012f) < 2e-3f;
    CHECK (match);
    e.setMonitor (false, -6.0f, false);

    // mute and push-to-talk
    e.setMute (true);
    render (e, in, bc, mon);
    CHECK (peak (bc.data() + 2000, bc.size() - 2000) < 1e-6f);
    e.setMute (false);
    e.setPtt (true, false);
    render (e, in, bc, mon);
    CHECK (peak (bc.data() + 2000, bc.size() - 2000) < 1e-6f);
    e.setPtt (true, true);
    render (e, in, bc, mon);
    CHECK (rms (bc.data() + 48000, 96000) > 0.01f);
    e.setPtt (false, false);

    // NaN / extreme input, bypass, noise profile
    std::vector<float> bad (4096, std::nanf (""));
    for (size_t i = 0; i < 100; ++i) bad[i] = 100.0f;
    render (e, bad, bc, mon);
    CHECK (finite (bc) && peak (bc.data(), bc.size()) <= 1.0f);
    e.setNoiseProfile (std::vector<float> (hlas::SpectralNoiseReducer::kBins, 1e-6f));
    CHECK (e.hasNoiseProfile());
    e.setBypass (true);
    render (e, in, bc, mon);
    CHECK (finite (bc));
    e.setBypass (false);
    e.clearNoiseProfile();
    CHECK (! e.hasNoiseProfile());

    // latency report on an offline engine must not crash and stays plausible
    const auto inf = e.info();
    CHECK (inf.monitorLatencyMs >= 0 && inf.broadcastLatencyMs >= 0);
    CHECK (AudioEngine::findCableInput ({ "Speakers", "CABLE Input (VB-Audio Virtual Cable)" }) == "CABLE Input (VB-Audio Virtual Cable)");
}

// ---------------------------------------------------------------- SecondaryOutput FIFO + resampler
void testSecondary()
{
    SECTION ("secondary output drift");
    SecondaryOutput so;
    so.prepareForTest (48000.0, 48000.0, 256);  // declared equal, but the consumer clock really runs 0.1 % fast
    const double inRate = 48000.0, outRate = 48048.0;
    const auto src = sine (1000.0, 0.5, 30.0, inRate);
    size_t pIdx = 0;
    double tIn = 0, tOut = 0;
    std::vector<float> out (256), all;
    const int blocks = static_cast<int> (20.0 * inRate / 256.0);
    int produced = 0, consumed = 0;
    while (produced < blocks)
    {
        if (tIn <= tOut) { so.push (src.data() + pIdx, 256); pIdx += 256; tIn += 256.0 / inRate; ++produced; }
        else { so.pull (out.data(), 256); all.insert (all.end(), out.begin(), out.end()); tOut += 256.0 / outRate; ++consumed; }
    }
    CHECK (so.underruns() == 0 && so.overflows() == 0);
    CHECK (so.currentRatio() < 1.0 && so.currentRatio() > 0.994);
    CHECK (so.fillSamples() > 256 && so.fillSamples() < 1280);
    size_t first = 0; while (first < all.size() && std::abs (all[first]) < 1e-9f) ++first;
    float maxStep = 0;
    for (size_t i = first + 2000; i < all.size(); ++i) maxStep = std::max (maxStep, std::abs (all[i] - all[i - 1]));
    CHECK (all.size() > 100000 && maxStep < 0.2f);  // a clean 1 kHz sine moves <= 0.5*2*sin(pi*1000/48000) = 0.065 per sample

    SecondaryOutput u;  // underrun: silence + counter
    u.prepareForTest (48000.0, 48000.0, 256);
    u.push (src.data(), 2048);
    std::vector<float> o (256);
    for (int i = 0; i < 20; ++i) u.pull (o.data(), 256);
    CHECK (u.underruns() >= 1 && peak (o.data(), 256) < 1e-9f);
    CHECK (u.latencyMs() >= 0);
}

void testSoundTest()
{
    SECTION ("sound test take");
    AudioEngine e;
    e.prepareOffline (48000.0, 512);
    e.testRecord (1.0);
    CHECK (e.testState() == AudioEngine::testRecording);
    const auto x = sine (220.0, 0.3, 1.5, 48000.0);
    std::vector<float> bc (x.size()), mon (x.size());
    e.processMono (x.data(), bc.data(), mon.data(), static_cast<int> (x.size()));
    CHECK (e.testState() == AudioEngine::testIdle);
    CHECK (std::abs (e.testLengthS() - 1.0) < 0.01);
    CHECK (std::abs (e.testRaw()[1000] - x[1000]) < 1e-6f);  // raw take is the untouched input
    float pk = 0; for (int i = 0; i < 48000; ++i) pk = std::max (pk, std::abs (e.testProcessed()[(size_t) i]));
    CHECK (pk > 0.01f);  // processed take carries audio
}

void testSecondaryInput()
{
    SECTION ("secondary input (mixer capture) drift");
    SecondaryInput si;
    si.prepareForTest (48000.0, 48000.0, 256);  // the capture clock really runs 0.1 % slow
    const double inRate = 47952.0, outRate = 48000.0;
    const auto src = sine (440.0, 0.5, 30.0, 48000.0);
    size_t pIdx = 0;
    double tIn = 0, tOut = 0;
    std::vector<float> l (256), r (256), all;
    int consumed = 0;
    while (consumed < static_cast<int> (20.0 * outRate / 256.0))
    {
        if (tIn <= tOut) { si.push (src.data() + pIdx, src.data() + pIdx, 256); pIdx += 256; tIn += 256.0 / inRate; }
        else { si.pull (l.data(), r.data(), 256); all.insert (all.end(), l.begin(), l.end()); tOut += 256.0 / outRate; ++consumed; }
    }
    size_t first = 0; while (first < all.size() && std::abs (all[first]) < 1e-9f) ++first;
    CHECK (first < 4000);
    // after settling: no dropouts (a dropout = a run of zeros inside the sine)
    CHECK (si.underruns() <= 1);
    float maxStep = 0;
    for (size_t i = first + 48000; i < all.size(); ++i) maxStep = std::max (maxStep, std::abs (all[i] - all[i - 1]));
    CHECK (maxStep < 0.1f);  // 440 Hz at 0.5 moves <= 0.029 per sample
}

// ---------------------------------------------------------------- Bridge
void testBridge (const juce::File& root)
{
    SECTION ("bridge");
    const auto dataDir = root.getChildFile ("bridge");
    std::vector<juce::String> events;
    {
        Bridge b ({ dataDir, false });
        b.emit = [&] (const juce::String& e, const var&) { events.push_back (e); };
        CHECK (ok (runCall (b, "ping")));
        CHECK (! ok (runCall (b, "nope")));
        auto st = runCall (b, "getState");
        CHECK (ok (st) && st["profiles"].size() == 3 && st["profile"]["params"].hasProperty ("gate") && st["pads"].size() == 0);
        CHECK (st["settings"]["monitor"]["enabled"] == var (false));
        CHECK (st["devices"].hasProperty ("inputs") && st["latency"].hasProperty ("monitorLatencyMs"));

        // params: clamped, output gain <= 0 dB
        auto prof = st["profile"]["params"];
        prof.getDynamicObject()->getProperty ("output").getDynamicObject()->setProperty ("gainDb", 6.0);
        prof.getDynamicObject()->getProperty ("gate").getDynamicObject()->setProperty ("thresholdDb", -40.0);
        auto sp = runCall (b, "setParams", obj ({ { "params", prof } }));
        CHECK (ok (sp) && static_cast<double> (sp["params"]["output"]["gainDb"]) <= 0.0 && std::abs (static_cast<double> (sp["params"]["gate"]["thresholdDb"]) + 40.0) < 1e-6);

        // profiles
        auto sa = runCall (b, "profiles.saveAs", obj ({ { "name", u8s ("Test Č") }, { "kind", "stream" } }));
        CHECK (ok (sa) && runCall (b, "profiles.list")["profiles"].size() == 4);
        const auto id = sa["profile"]["id"].toString();
        auto rn = runCall (b, "profiles.rename", obj ({ { "id", id }, { "name", u8s ("Test Ž") } }));
        CHECK (ok (rn) && rn["profile"]["name"].toString() == u8s ("Test Ž") && rn["profile"]["id"].toString() != id);
        auto exp = runCall (b, "profiles.exportPath", obj ({ { "id", rn["profile"]["id"] } }));
        CHECK (ok (exp) && juce::File (exp["path"].toString()).existsAsFile());
        auto imp = runCall (b, "profiles.import", obj ({ { "path", exp["path"] } }));
        CHECK (ok (imp) && runCall (b, "profiles.list")["profiles"].size() == 5);
        CHECK (ok (runCall (b, "profiles.delete", obj ({ { "id", imp["profile"]["id"] } }))));
        CHECK (ok (runCall (b, "profiles.load", obj ({ { "id", runCall (b, "profiles.list")["profiles"][0]["id"] } }))));
        CHECK (ok (runCall (b, "profiles.delete", obj ({ { "id", rn["profile"]["id"] } }))));
        CHECK (runCall (b, "profiles.list")["profiles"].size() == 3);
        CHECK (! ok (runCall (b, "profiles.load", obj ({ { "id", "nonexistent" } }))));

        CHECK (ok (runCall (b, "setMonitor", obj ({ { "enabled", true }, { "volumeDb", -9.0 }, { "source", "broadcast" } }))));
        CHECK (ok (runCall (b, "setMute", obj ({ { "on", true } }))) && ok (runCall (b, "setBypass", obj ({ { "on", true } }))));
        runCall (b, "setMute", obj ({ { "on", false } })); runCall (b, "setBypass", obj ({ { "on", false } }));
        runCall (b, "setSettings", obj ({ { "duckDb", -12.0 } }));
        runCall (b, "setMonitor", obj ({ { "enabled", false } }));

        // pads
        const auto wavFile = root.getChildFile ("pad-src.wav");
        writeWav (wavFile, sine (600, 0.3, 0.4, 44100.0), 44100.0);
        auto pa = runCall (b, "pads.add", obj ({ { "filePath", wavFile.getFullPathName() } }));
        CHECK (ok (pa) && juce::File (pa["pad"]["file"].toString()).isAChildOf (b.storage().soundsDir()));
        for (int i = 0; i < 10; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);  // background decode
        const auto pid = pa["pad"]["id"];
        CHECK (ok (runCall (b, "pads.update", obj ({ { "id", pid }, { "gainDb", -6.0 }, { "loop", false } }))));
        CHECK (ok (runCall (b, "pads.play", obj ({ { "id", pid } }))) && ok (runCall (b, "pads.stopAll")));
        CHECK (! ok (runCall (b, "pads.add", obj ({ { "filePath", "/no/such.wav" } }))));
        CHECK (runCall (b, "getState")["pads"].size() == 1);

        // calibration through the engine's raw tap
        auto& e = b.engine();
        std::vector<float> bc, mon;
        CHECK (ok (runCall (b, "calib.begin", obj ({ { "kind", "speaking" } }))));
        CHECK (ok (runCall (b, "calib.startStep", obj ({ { "step", "silence" } }))));
        std::vector<float> quiet (static_cast<size_t> (4 * kSr)); juce::Random rnd (5);
        for (auto& x : quiet) x = 0.001f * (rnd.nextFloat() - 0.5f);
        render (e, quiet, bc, mon);
        auto stop = runCall (b, "calib.stopStep");
        CHECK (ok (stop) && stop["report"].hasProperty ("messageCs"));
        CHECK (ok (runCall (b, "calib.startStep", obj ({ { "step", "reading" } }))));
        render (e, speechLike (4.0), bc, mon);
        stop = runCall (b, "calib.stopStep");
        CHECK (ok (stop));
        auto comp = runCall (b, "calib.compute");
        CHECK (ok (comp) && comp["explanation"].size() > 0 && comp["params"].hasProperty ("eq"));
        auto ap = runCall (b, "calib.apply", obj ({ { "name", "Kalibrace test" } }));
        CHECK (ok (ap) && ap["profile"]["name"].toString() == "Kalibrace test");

        // coach: steady 220 Hz hum scored as sustain
        CHECK (ok (runCall (b, "coach.start", obj ({ { "exercise", "S6" } }))));
        render (e, sine (220.0, 0.3, 3.0, kSr), bc, mon);
        auto cs = runCall (b, "coach.stop");
        CHECK (ok (cs) && ok (cs["result"]) && static_cast<double> (cs["result"]["sdCents"]) < 20.0);
        CHECK (runCall (b, "coach.history")["sessions"].size() == 1);
        CHECK (! ok (runCall (b, "coach.setBaseline")));
        CHECK (ok (runCall (b, "coach.start", obj ({ { "exercise", "T1" } }))));
        render (e, speechLike (3.0), bc, mon);
        cs = runCall (b, "coach.stop");
        CHECK (ok (cs));
        CHECK (! ok (runCall (b, "coach.start", obj ({}))));  // no exercise

        auto rs = runCall (b, "replay.save");
        CHECK (ok (rs) && juce::File (rs["path"].toString()).getSize() > 10000);
        CHECK (ok (runCall (b, "about")) && runCall (b, "about")["libraries"].size() == 5);
        CHECK (std::find (events.begin(), events.end(), "state") != events.end());  // calib.apply emitted state
    }
    { // settings, profile and history survive a restart
        Bridge b ({ dataDir, false });
        auto st = runCall (b, "getState");
        CHECK (st["profile"]["name"].toString() == "Kalibrace test");
        CHECK (st["pads"].size() == 1);
        CHECK (std::abs (static_cast<double> (st["settings"]["monitor"]["volumeDb"]) + 9.0) < 1e-6);
        CHECK (std::abs (static_cast<double> (st["settings"]["duckDb"]) + 12.0) < 1e-6);
        CHECK (runCall (b, "coach.history")["sessions"].size() >= 1);
    }
}

// Device failures must not crash or throw: a bogus device name falls back to defaults / reports a toast.
void testDeviceFailure()
{
    SECTION ("device failure robustness");
    AudioEngine e;
    int toasts = 0;
    e.onToast = [&] (const juce::String&, const juce::String&) { ++toasts; };
    AudioEngine::Config c;
    c.inputDevice = "Neexistující mikrofon"; c.monitorDevice = "Neexistující sluchátka"; c.broadcastDevice = "Neexistující CABLE";
    e.start (c);
    e.maintain();
    CHECK (toasts >= 1);  // at least the broadcast device failure is announced
    e.stop();
}
}  // namespace

static void testHotkeyParse()
{
    SECTION ("hotkey parse");
    unsigned m = 0, vk = 0;
    CHECK (GlobalHotkeys::parse ("Ctrl+Shift+M", m, vk) && m == 0x6 && vk == 'M');
    CHECK (GlobalHotkeys::parse ("F5", m, vk) && m == 0 && vk == 0x74);
    CHECK (GlobalHotkeys::parse ("Alt+7", m, vk) && m == 0x1 && vk == '7');
    CHECK (GlobalHotkeys::parse ("Ctrl+ArrowUp", m, vk) && vk == 0x26);
    CHECK (! GlobalHotkeys::parse ("", m, vk));
    CHECK (! GlobalHotkeys::parse ("Hyper+X", m, vk));
    CHECK (! GlobalHotkeys::parse ("F25", m, vk));
}

int runSelfTest()
{
    testHotkeyParse();
    const auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("hlasivka-selftest-" + juce::Uuid().toString().substring (0, 8));
    root.createDirectory();
    testStorage (root);
    testSoundboard (root);
    testEngine (root);
    testSecondary();
    testSecondaryInput();
    testSoundTest();
    testBridge (root);
    testDeviceFailure();
    root.deleteRecursively();
    std::fprintf (stderr, "[selftest] %d checks, %d failed\n", checks, fails);
    return fails == 0 ? 0 : 1;
}
