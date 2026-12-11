#include "Bridge.h"
#include "I18n.h"
#include "CableSetup.h"
#include "ProcessLoopback.h"

#include <cmath>
#include <hlas/json.h>
#include <hlas/version.h>

namespace
{
using juce::var;

var newObj() { return var (new juce::DynamicObject()); }
void put (var& o, const char* k, const var& v) { o.getDynamicObject()->setProperty (k, v); }
var okVar() { auto o = newObj(); put (o, "ok", true); return o; }
var fail (const char* code, const juce::String& cs)
{
    auto o = newObj();
    put (o, "ok", false); put (o, "error", code); put (o, "messageCs", cs);
    return o;
}
bool has (const var& a, const char* k) { return a.hasProperty (k); }
bool getBool (const var& a, const char* k, bool d) { return has (a, k) ? static_cast<bool> (a[k]) : d; }
double getNum (const var& a, const char* k, double d) { return has (a, k) ? static_cast<double> (a[k]) : d; }
juce::String getStr (const var& a, const char* k, const juce::String& d = {}) { return has (a, k) ? a[k].toString() : d; }
var strArray (const juce::StringArray& s) { juce::Array<var> a; for (auto& x : s) a.add (x); return var (a); }

var paramsToVar (const hlas::ChainParams& p)
{
    hlas::Profile pr;
    pr.params = p;
    return parseJsonVar (hlas::profileToJson (pr))["params"];
}
bool paramsFromVar (const var& v, hlas::ChainParams& out)
{
    if (v.getDynamicObject() == nullptr) return false;
    auto wrap = newObj();
    put (wrap, "params", v);
    hlas::Profile pr;
    if (! hlas::profileFromJson (toJsonText (wrap), pr)) return false;
    out = pr.params;
    return true;
}
hlas::ProfileKind kindFrom (const juce::String& s, hlas::ProfileKind d)
{
    if (s == "singing") return hlas::ProfileKind::Singing;
    if (s == "speaking") return hlas::ProfileKind::Speaking;
    if (s == "stream") return hlas::ProfileKind::Stream;
    return d;
}
const char* kindName (hlas::ProfileKind k) { return k == hlas::ProfileKind::Singing ? "singing" : k == hlas::ProfileKind::Stream ? "stream" : "speaking"; }
const char* kStepNames[] = { "level", "silence", "reading", "sibilance", "plosives", "range" };

int stepIndex (const var& v)
{
    if (v.isInt() || v.isDouble()) return juce::jlimit (-1, 5, static_cast<int> (v));
    for (int i = 0; i < 6; ++i) if (v.toString() == kStepNames[i]) return i;
    return -1;
}
juce::String noteName (double midi)
{
    static const char* n[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "B", "H" };
    const int m = static_cast<int> (std::lround (midi));
    return juce::String (n[((m % 12) + 12) % 12]) + juce::String (m / 12 - 1);
}
var metricsVar (const hlas::Measurements& m)
{
    auto o = newObj();
    put (o, "speechPeakDb", m.speechPeakDb); put (o, "noiseFloorDb", m.noiseFloorDb); put (o, "speechRmsDb", m.speechRmsDb);
    put (o, "snrDb", m.snrDb); put (o, "activeSpeechS", m.activeSpeechS); put (o, "mudExcessDb", m.mudExcessDb);
    put (o, "sibilanceHz", m.sibilanceHz); put (o, "sibilanceLevelDb", m.sibilanceLevelDb);
    put (o, "plosivePeakDb", m.plosivePeakDb); put (o, "loudnessRangeDb", m.loudnessRangeDb);
    put (o, "lowMidi", m.lowMidi); put (o, "highMidi", m.highMidi);
    put (o, "verifiedLufs", m.verifiedLufs); put (o, "verifiedPeakDb", m.verifiedPeakDb); put (o, "residualNoiseDb", m.residualNoiseDb);
    return o;
}
}  // namespace

// ---------------------------------------------------------------- lifecycle
void Bridge::applyLanguage()
{
    const auto lang = settings.language.isNotEmpty() ? settings.language
                                                      : juce::SystemStats::getUserLanguage().substring (0, 2).toLowerCase();
    hlas::gEnglish = lang != "cs" && lang != "sk";
}

Bridge::Bridge (Options o) : store (o.dataDir), openDevices (o.openDevices)
{
    settings = store.loadSettings();
    applyLanguage();
    store.ensureDefaultProfiles();
    history = store.loadHistory();
    bests = store.loadBests();
    baseline = store.loadBaseline();

    eng.onToast = [this] (const juce::String& k, const juce::String& t) { toast (k, t); };
    eng.soundboard().onChanged = [this] { persistPads(); emitState(); };

    // Pads (decoded in the background).
    for (auto cfg : store.loadPads())
    {
        juce::String err;
        if (! juce::File (cfg.file).existsAsFile()) { toast ("warn", T ("Zvuk \"", "Sound \"") + cfg.name + T ("\" už neexistuje, odebírám ho z tabule.", "\" no longer exists, removing it from the board.")); continue; }
        eng.soundboard().add (cfg, false, err);
    }
    persistPads();

    // Current profile.
    auto profiles = store.listProfiles();
    StoredProfile sp;
    if (! store.loadProfile (settings.currentProfileId, sp))
    {
        for (auto& p : profiles) if (p.profile.kind == hlas::ProfileKind::Speaking) { sp = p; break; }
        if (sp.id.isEmpty() && ! profiles.empty()) sp = profiles.front();
    }
    activate (sp);
    eng.soundboard().setDuckDb (settings.duckDb);

    registerMethods();
    if (openDevices) startEngine();
    else eng.prepareOffline (48000.0, 1024);
    startTimerHz (30);
}

Bridge::~Bridge()
{
    stopTimer();
    for (int i = 0; i < 500 && busy.load() > 0; ++i) juce::Thread::sleep (10);
    alive->store (false);
    for (auto& e : mutedApps) procloop::setMuted (e, false);  // never leave a user's app muted behind
    eng.stop();
}

void Bridge::toast (const juce::String& kind, const juce::String& textCs)
{
    auto o = newObj();
    put (o, "kind", kind); put (o, "textCs", textCs);
    if (emit && uiReady) emit ("toast", o);
    else pendingToasts.push_back (o);
}

void Bridge::flushPending()
{
    if (! emit) return;
    auto q = std::move (pendingToasts);
    pendingToasts.clear();
    for (auto& t : q) emit ("toast", t);
}

namespace
{
int monitorSourceId (const juce::String& s) { return s == "broadcast" ? 1 : s == "auto" ? 2 : 0; }
juce::var eqVar (const hlas::ChainParams::Eq& e)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("on", e.on); o->setProperty ("hpfHz", e.hpfHz);
    auto shelf = [] (const hlas::ShelfParams& s) { auto* x = new juce::DynamicObject(); x->setProperty ("freq", s.freq); x->setProperty ("gainDb", s.gainDb); return juce::var (x); };
    o->setProperty ("lowShelf", shelf (e.lowShelf)); o->setProperty ("highShelf", shelf (e.highShelf));
    juce::Array<juce::var> bands;
    for (auto& b : e.bands)
    {
        auto* x = new juce::DynamicObject();
        x->setProperty ("on", b.on); x->setProperty ("freq", b.freq); x->setProperty ("gainDb", b.gainDb); x->setProperty ("q", b.q);
        bands.add (juce::var (x));
    }
    o->setProperty ("bands", bands);
    return juce::var (o);
}
void eqFrom (const juce::var& v, hlas::ChainParams::Eq& e)
{
    if (! v.isObject()) return;
    auto num = [] (const juce::var& x, float d, float lo, float hi) { return x.isVoid() ? d : juce::jlimit (lo, hi, static_cast<float> (static_cast<double> (x))); };
    if (v.hasProperty ("on")) e.on = static_cast<bool> (v["on"]);
    e.hpfHz = num (v["hpfHz"], e.hpfHz, 0.0f, 300.0f);
    e.lowShelf.freq = num (v["lowShelf"]["freq"], e.lowShelf.freq, 20.0f, 500.0f); e.lowShelf.gainDb = num (v["lowShelf"]["gainDb"], e.lowShelf.gainDb, -12.0f, 12.0f);
    e.highShelf.freq = num (v["highShelf"]["freq"], e.highShelf.freq, 3000.0f, 18000.0f); e.highShelf.gainDb = num (v["highShelf"]["gainDb"], e.highShelf.gainDb, -12.0f, 12.0f);
    if (auto* arr = v["bands"].getArray())
        for (int i = 0; i < juce::jmin (6, arr->size()); ++i)
        {
            const auto& b = (*arr)[i];
            auto& d = e.bands[i];
            if (b.hasProperty ("on")) d.on = static_cast<bool> (b["on"]);
            d.freq = num (b["freq"], d.freq, 20.0f, 18000.0f); d.gainDb = num (b["gainDb"], d.gainDb, -12.0f, 12.0f); d.q = num (b["q"], d.q, 0.3f, 8.0f);
        }
}
juce::StringArray srcFrom (const juce::var& v)
{
    juce::StringArray s;
    if (auto* arr = v.getArray()) for (auto& x : *arr) { const auto n = x.toString(); if (n.isNotEmpty() && ! s.contains (n) && s.size() < 4) s.add (n); }
    return s;
}
juce::var srcVar (const juce::StringArray& s)
{
    juce::Array<juce::var> a;
    for (auto& x : s) a.add (x);
    return juce::var (a);
}
AudioEngine::Mixer mixerFrom (const juce::var& v, AudioEngine::Mixer m = {})
{
    auto num = [&] (const char* k, float& f) { if (v.hasProperty (k)) f = static_cast<float> (static_cast<double> (v[k])); };
    auto flag = [&] (const char* k, bool& b) { if (v.hasProperty (k)) b = static_cast<bool> (v[k]); };
    if (v.hasProperty ("mediaSrc")) m.mediaSrc = srcFrom (v["mediaSrc"]);
    if (v.hasProperty ("chatSrc")) m.chatSrc = srcFrom (v["chatSrc"]);
    if (v.hasProperty ("mutedApps")) m.mutedApps = srcFrom (v["mutedApps"]);
    num ("mediaDb", m.mediaDb); num ("chatDb", m.chatDb); num ("micDb", m.micDb); num ("masterDb", m.masterDb); num ("chatMix", m.chatMix);
    flag ("mediaMute", m.mediaMute); flag ("chatMute", m.chatMute); flag ("masterMute", m.masterMute);
    flag ("shareMedia", m.shareMedia); num ("shareDb", m.shareDb); flag ("duck", m.duck); num ("duckDb", m.duckDb);
    if (v.hasProperty ("presetsJson")) m.presetsJson = v["presetsJson"].toString();
    eqFrom (v["masterEq"], m.masterEq); eqFrom (v["mediaEq"], m.mediaEq); eqFrom (v["chatEq"], m.chatEq);
    return m;
}
juce::var mixerVar (const AudioEngine::Mixer& m)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("mediaSrc", srcVar (m.mediaSrc)); o->setProperty ("chatSrc", srcVar (m.chatSrc)); o->setProperty ("mutedApps", srcVar (m.mutedApps));
    o->setProperty ("mediaDb", m.mediaDb); o->setProperty ("chatDb", m.chatDb); o->setProperty ("micDb", m.micDb);
    o->setProperty ("masterDb", m.masterDb); o->setProperty ("chatMix", m.chatMix);
    o->setProperty ("mediaMute", m.mediaMute); o->setProperty ("chatMute", m.chatMute); o->setProperty ("masterMute", m.masterMute);
    o->setProperty ("shareMedia", m.shareMedia); o->setProperty ("shareDb", m.shareDb); o->setProperty ("duck", m.duck); o->setProperty ("duckDb", m.duckDb);
    o->setProperty ("presetsJson", m.presetsJson);
    o->setProperty ("masterEq", eqVar (m.masterEq)); o->setProperty ("mediaEq", eqVar (m.mediaEq)); o->setProperty ("chatEq", eqVar (m.chatEq));
    return juce::var (o);
}
} // namespace

void Bridge::startEngine()
{
    eng.setMixer (mixerFrom (settings.mixer));
    applyMutes();
    AudioEngine::Config c;
    c.inputDevice = settings.inputDevice; c.monitorDevice = settings.monitorDevice; c.broadcastDevice = settings.broadcastDevice;
    c.inputChannel = settings.inputChannel; c.lowLatency = settings.lowLatency; c.bufferSamples = settings.bufferSamples;
    eng.setMonitor (settings.monitorEnabled, settings.monitorVolumeDb, monitorSourceId (settings.monitorSource));
    eng.setPtt (settings.pttEnabled, pttDown);
    eng.setMute (mute);
    eng.setBypass (bypass);
    eng.start (c);
    eng.setParams (current.profile.params);
}

void Bridge::activate (const StoredProfile& sp)
{
    current = sp;
    dirty = false;
    savedParamsKey = juce::JSON::toString (paramsToVar (sp.profile.params), true);
    eng.setParams (sp.profile.params);
    if (sp.noiseProfile.empty()) eng.clearNoiseProfile(); else eng.setNoiseProfile (sp.noiseProfile);
    settings.currentProfileId = sp.id;
    saveSettings();
}

void Bridge::runBg (std::function<void()> work, std::function<void()> finish)
{
    ++busy;
    auto flag = alive;
    juce::Thread::launch ([this, flag, work = std::move (work), finish = std::move (finish)]
    {
        work();
        juce::MessageManager::callAsync ([flag, finish] { if (flag->load()) finish(); });
        --busy;
    });
}

// ---------------------------------------------------------------- JSON builders
var Bridge::profileVar (const StoredProfile& sp) const
{
    auto v = parseJsonVar (hlas::profileToJson (sp.profile));
    if (v.getDynamicObject() == nullptr) v = newObj();
    put (v, "id", sp.id);
    put (v, "hasNoiseProfile", ! sp.noiseProfile.empty());
    return v;
}

var Bridge::profilesListVar() const
{
    juce::Array<var> a;
    for (auto& sp : store.listProfiles())
    {
        auto o = newObj();
        put (o, "id", sp.id); put (o, "name", juce::String::fromUTF8 (sp.profile.name.c_str()));
        put (o, "kind", kindName (sp.profile.kind)); put (o, "hasNoiseProfile", ! sp.noiseProfile.empty());
        a.add (o);
    }
    return var (a);
}

var Bridge::padVar (const PadConfig& c)
{
    auto v = c.toVar();
    bool playing = false;
    for (auto& id : eng.soundboard().playingIds()) playing = playing || id == c.id;
    put (v, "playing", playing);
    return v;
}

var Bridge::padsVar()
{
    juce::Array<var> a;
    for (auto& p : eng.soundboard().pads()) a.add (padVar (p));
    return var (a);
}

var Bridge::settingsVar() const
{
    auto s = newObj();
    auto m = newObj();
    put (m, "enabled", settings.monitorEnabled); put (m, "volumeDb", settings.monitorVolumeDb); put (m, "source", settings.monitorSource);
    put (s, "monitor", m);
    put (s, "duckDb", settings.duckDb);
    auto p = newObj();
    put (p, "enabled", settings.pttEnabled); put (p, "down", pttDown);
    put (s, "ptt", p);
    put (s, "mute", mute); put (s, "bypass", bypass); put (s, "firstRun", settings.firstRun);
    put (s, "hotkeys", settings.hotkeys);
    put (s, "autostart", settings.autostart); put (s, "tray", settings.trayOnClose); put (s, "globalHotkeys", settings.globalHotkeys);
    put (s, "language", settings.language); put (s, "lang", hlas::gEnglish.load() ? "en" : "cs");
    return s;
}

var Bridge::metersVar()
{
    const auto& m = eng.chainMeters();
    const auto lv = eng.levels();
    const auto in = eng.info();
    auto o = newObj();
    put (o, "inputPeakDb", m.inputPeakDb.load()); put (o, "inputRmsDb", m.inputRmsDb.load());
    put (o, "gateOpen", m.gateOpen.load()); put (o, "gateGainDb", m.gateGainDb.load());
    put (o, "denoiseVad", m.denoiseVad.load()); put (o, "levelerGainDb", m.levelerGainDb.load()); put (o, "deesserReductionDb", m.deesserReductionDb.load());
    put (o, "compGainReductionDb", m.compGainReductionDb.load()); put (o, "limiterReductionDb", m.limiterReductionDb.load());
    put (o, "outputPeakDb", m.outputPeakDb.load()); put (o, "outputMomentaryLufs", m.outputMomentaryLufs.load());
    put (o, "outputShortTermLufs", m.outputShortTermLufs.load());
    put (o, "monitorPeakDb", lv.monitorPeakDb); put (o, "broadcastPeakDb", lv.broadcastPeakDb);
    put (o, "secondaryUnderruns", static_cast<juce::int64> (in.secondaryUnderruns));
    put (o, "mediaPeakDb", lv.mediaPeakDb); put (o, "chatPeakDb", lv.chatPeakDb);
    put (o, "cpuPercent", in.cpuPercent);
    put (o, "monitorLatencyMs", in.monitorLatencyMs); put (o, "broadcastLatencyMs", in.broadcastLatencyMs);
    juce::Array<var> playing;
    for (auto& id : eng.soundboard().playingIds()) playing.add (id);
    put (o, "padsPlaying", var (playing));
    put (o, "muted", mute);
    return o;
}

var Bridge::stateVar()
{
    const auto in = eng.info();
    auto s = okVar();
    put (s, "version", juce::String (hlas::versionString()));
    put (s, "running", in.running);
    put (s, "vbcableDetected", eng.vbCableDetected()); put (s, "cableAutoInstall", CableSetup::supported());
    auto d = newObj();
    put (d, "types", strArray (eng.deviceTypes())); put (d, "currentType", eng.currentType());
    put (d, "inputs", strArray (eng.inputNames())); put (d, "outputs", strArray (eng.outputNames()));
    { auto sp = eng.outputNames(); for (int i = sp.size(); --i >= 0;) if (AudioEngine::isVirtualDevice (sp[i]) && ! sp[i].containsIgnoreCase ("Hlasivka Media") && ! sp[i].containsIgnoreCase ("Hlasivka Chat")) sp.remove (i);
      put (d, "speakers", strArray (sp)); }
    put (s, "devices", d);
    auto sel = newObj();
    put (sel, "input", settings.inputDevice); put (sel, "inputChannel", settings.inputChannel);
    put (sel, "monitorOutput", settings.monitorDevice); put (sel, "broadcastOutput", settings.broadcastDevice);
    put (sel, "broadcastResolved", in.broadcastName.isNotEmpty() ? in.broadcastName
                                       : (settings.broadcastDevice.isNotEmpty() ? settings.broadcastDevice
                                                                                 : AudioEngine::findCableInput (eng.outputNames())));
    put (sel, "lowLatency", settings.lowLatency); put (sel, "bufferSamples", settings.bufferSamples);
    put (s, "selected", sel);
    put (s, "settings", settingsVar());
    put (s, "mixer", mixerVar (eng.mixer()));
    put (s, "profiles", profilesListVar());
    put (s, "currentId", current.id);
    put (s, "profile", profileVar (current));
    put (s, "dirty", dirty);
    auto lat = newObj();
    put (lat, "monitorLatencyMs", in.monitorLatencyMs); put (lat, "broadcastLatencyMs", in.broadcastLatencyMs);
    put (lat, "sampleRate", in.sampleRate); put (lat, "bufferSamples", in.bufferSamples);
    put (lat, "inputLatencySamples", in.inputLatencySamples); put (lat, "outputLatencySamples", in.outputLatencySamples);
    put (lat, "chainLatencySamples", in.chainLatencySamples); put (lat, "secondaryOpen", in.secondaryOpen);
    put (lat, "sameDevice", in.sameDevice); put (lat, "broadcastDevice", in.broadcastName); put (lat, "deviceType", in.deviceType);
    put (lat, "denoiserActive", in.denoiserActive);
    put (lat, "mediaOpen", in.mediaOpen); put (lat, "chatOpen", in.chatOpen);
    put (s, "latency", lat);
    put (s, "meters", metersVar());
    put (s, "pads", padsVar());
    return s;
}

void Bridge::runAction (const juce::String& action)
{
    auto run = [this] (const char* m, var args) { call (m, args, [] (const var&) {}); };
    auto o = [] (const char* k, bool v) { auto x = newObj(); put (x, k, v); return x; };
    if (action == "mute") run ("setMute", o ("on", ! mute));
    else if (action == "ab") run ("setBypass", o ("on", ! bypass));
    else if (action == "stopAll") run ("pads.stopAll", newObj());
    else if (action == "replay")
        call ("replay.save", newObj(), [this] (const var& r) { if ((bool) r["ok"]) toast ("info", T ("Uloženo posledních 30 s: ", "Saved the last 30 s: ") + juce::File (r["path"].toString()).getFileName()); });
    else if (action == "nextProfile")
    {
        const auto list = store.listProfiles();
        if (list.empty()) return;
        size_t i = 0;
        while (i < list.size() && list[i].id != current.id) ++i;
        auto x = newObj(); put (x, "id", list[(i + 1) % list.size()].id);
        call ("profiles.load", x, [this] (const var& r) { if ((bool) r["ok"]) toast ("info", "Profil: " + r["profile"]["name"].toString()); });
    }
    else if (action.startsWith ("pad:")) { auto x = newObj(); put (x, "id", action.fromFirstOccurrenceOf (":", false, false)); run ("pads.play", x); }
    emitState();
}

void Bridge::setPttDown (bool down)
{
    auto x = newObj(); put (x, "down", down);
    call ("setPtt", x, [] (const var&) {});
}

void Bridge::emitState()
{
    if (emit) emit ("state", stateVar());
}

// ---------------------------------------------------------------- timer
// Routed apps whose own output is muted (so the mixer is the only way to hear them). Retried every 3 s for apps that start later.
void Bridge::applyMutes()
{
    std::set<std::string> want;
    for (auto& s : eng.mixer().mutedApps)
        if ((eng.mixer().mediaSrc.contains ("app:" + s) || eng.mixer().chatSrc.contains ("app:" + s))) want.insert (s.toStdString());
    for (auto it = mutedApps.begin(); it != mutedApps.end();)
        if (want.count (*it) == 0) { procloop::setMuted (*it, false); it = mutedApps.erase (it); } else ++it;
    for (auto& e : want)
        if (procloop::setMuted (e, true)) mutedApps.insert (e);
}

void Bridge::timerCallback()
{
    eng.soundboard().purgeRetired();
    if (++tick % 90 == 0) { eng.maintain(); applyMutes(); }
    if (! emit) return;
    emit ("meters", metersVar());

    const auto lv = eng.levels();
    auto p = newObj();
    const double midi = lv.pitchHz > 0.0f ? 69.0 + 12.0 * std::log2 (lv.pitchHz / 440.0) : 0.0;
    put (p, "hz", lv.pitchHz); put (p, "midi", midi);
    put (p, "cents", lv.pitchHz > 0.0f ? (midi - std::round (midi)) * 100.0 : 0.0);
    put (p, "clarity", lv.pitchClarity); put (p, "noteCs", lv.pitchHz > 0.0f ? noteName (midi) : juce::String());
    emit ("pitch", p);

    if (eng.recorder().capturing() && calibStep >= 0)
    {
        auto c = newObj();
        put (c, "step", kStepNames[calibStep]); put (c, "seconds", eng.recorder().captureSeconds());
        put (c, "peakDb", eng.chainMeters().inputPeakDb.load()); put (c, "rmsDb", eng.chainMeters().inputRmsDb.load());
        emit ("calib.level", c);
    }
}

// ---------------------------------------------------------------- dispatch
void Bridge::call (const juce::String& method, const var& args, Done done)
{
    if (auto it = sync.find (method); it != sync.end())
    {
        done (it->second (args));
        return;
    }
    if (auto it = async.find (method); it != async.end())
    {
        it->second (args, std::move (done));
        return;
    }
    done (fail ("unknown_method", T ("Neznámá metoda: ", "Unknown method: ") + method));
}

juce::var Bridge::coachFinish (const juce::String& ex, double target, const std::vector<hlas::PitchFrame>& tr)
{
    using namespace hlas::coach;
    auto r = okVar();
    put (r, "exercise", ex);
    SessionRecord rec;
    rec.exercise = ex.toStdString();
    rec.dateIso = Storage::nowIso().toStdString();
    bool usable = ! tr.empty();
    double score = 0.0;
    if (ex == "S1")
    {
        const auto s = scoreWarmup (tr);
        put (r, "pass", s.pass); put (r, "voicedS", s.voicedS); put (r, "longestBreakS", s.longestBreakS);
        rec.durationS = s.voicedS; score = s.pass ? 100.0 : 0.0; usable = s.voicedS > 0.0;
    }
    else if (ex == "S2")
    {
        const auto s = scoreRange (tr);
        usable = s.ok;
        put (r, "lowMidi", s.lowMidi); put (r, "highMidi", s.highMidi); put (r, "lowHz", s.lowHz); put (r, "highHz", s.highHz);
        put (r, "lowNote", juce::String (s.lowNote)); put (r, "highNote", juce::String (s.highNote)); put (r, "cracks", s.cracks);
        rec.lowMidi = s.lowMidi; rec.highMidi = s.highMidi; rec.cracks = s.cracks;
    }
    else if (ex == "S3")
    {
        const auto s = scorePitchMatch (tr, target);
        usable = s.ok;
        static const char* tiers[] = { "miss", "ok", "good", "great" };
        put (r, "meanCents", s.meanCents); put (r, "sdCents", s.sdCents); put (r, "score", s.score);
        put (r, "tier", tiers[static_cast<int> (s.tier)]); put (r, "targetMidi", target);
        rec.targetMidi = target; rec.meanCents = s.meanCents; rec.sdCents = s.sdCents; score = s.score;
    }
    else if (ex == "S6")
    {
        const auto s = scoreSustain (tr);
        usable = s.ok;
        put (r, "durationS", s.durationS); put (r, "sdCents", s.sdCents); put (r, "driftCentsPerS", s.driftCentsPerS);
        put (r, "vibratoRateHz", s.vibratoRateHz); put (r, "vibratoExtentCents", s.vibratoExtentCents); put (r, "hasVibrato", s.hasVibrato);
        rec.durationS = s.durationS; rec.sdCents = s.sdCents; rec.driftCentsPerS = s.driftCentsPerS;
    }
    else if (ex == "S7")
    {
        const double mpt = maxPhonationTimeS (tr);
        usable = mpt > 0.0;
        put (r, "mptS", mpt);
        rec.mptS = mpt; rec.durationS = mpt;
    }
    else if (ex == "T1")
    {
        const auto s = speakingStats (tr);
        usable = s.ok;
        put (r, "medianHz", s.medianHz); put (r, "sdSemitones", s.sdSemitones); put (r, "rangeSemitones", s.rangeSemitones);
        rec.medianHz = s.medianHz;
        if (s.ok) lastT1 = s;
    }
    else if (ex == "T5")
    {
        if (! baseline.ok) return fail ("no_baseline", "Nejdřív změř a ulož základní hlas (cvičení T1, pak „Nastavit základ“).");
        const auto e = expressiveness (speakingStats (tr), baseline);
        usable = e.ok;
        put (r, "sdRatio", e.sdRatio); put (r, "rangeRatio", e.rangeRatio);
        score = juce::jlimit (0.0, 100.0, e.sdRatio * 50.0);
    }
    else
        return fail ("bad_exercise", "Neznámé cvičení: " + ex);

    put (r, "ok", usable);
    put (r, "score", score);
    if (! usable)
    {
        put (r, "messageCs", "Nezachytil jsem použitelný hlas. Zkus to znovu blíž k mikrofonu a hlasitěji.");
        return r;
    }
    rec.score = score;
    const int flags = updatePersonalBests (bests, rec);
    history.push_back (rec);
    bests.weekSessions = countWeekSessions (history, rec.dateIso);
    store.saveHistory (history);
    store.saveBests (bests);
    juce::Array<var> nb;
    if (flags & kBestPitch) nb.add ("pitch");
    if (flags & kBestSustain) nb.add ("sustain");
    if (flags & kBestMpt) nb.add ("mpt");
    if (flags & kBestRange) nb.add ("range");
    put (r, "newBests", var (nb));
    return r;
}

void Bridge::registerMethods()
{
    auto bestsVar = [this]
    {
        auto o = parseJsonVar (hlas::coach::bestsToJson (bests));
        if (o.getDynamicObject() == nullptr) o = newObj();
        return o;
    };
    auto stateReply = [this] { return stateVar(); };

    sync["ping"] = [] (const var&) { auto o = okVar(); put (o, "version", juce::String (hlas::versionString())); return o; };
    sync["getState"] = [this, stateReply] (const var&)
    {
        uiReady = true;  // the page is alive: deliver toasts queued during start-up
        juce::MessageManager::callAsync ([flag = alive, this] { if (flag->load()) flushPending(); });
        return stateReply();
    };

    auto reopen = [this, stateReply]
    {
        saveSettings();
        startEngine();
        auto s = stateReply();
        if (emit) emit ("state", s);
        return s;
    };
    sync["setDevices"] = [this, reopen] (const var& a)
    {
        if (has (a, "input")) settings.inputDevice = getStr (a, "input");
        if (has (a, "inputChannel")) settings.inputChannel = juce::jlimit (-1, 63, static_cast<int> (getNum (a, "inputChannel", -1)));
        if (has (a, "monitorOutput")) settings.monitorDevice = getStr (a, "monitorOutput");
        if (has (a, "broadcastOutput")) settings.broadcastDevice = getStr (a, "broadcastOutput");
        if (has (a, "bufferSamples")) settings.bufferSamples = juce::jlimit (0, 8192, static_cast<int> (getNum (a, "bufferSamples", 0)));
        return reopen();
    };
    sync["setLowLatency"] = [this, reopen] (const var& a) { settings.lowLatency = getBool (a, "on", false); return reopen(); };
    sync["setMonitor"] = [this] (const var& a)
    {
        settings.monitorEnabled = getBool (a, "enabled", settings.monitorEnabled);
        settings.monitorVolumeDb = juce::jlimit (-60.0f, 0.0f, static_cast<float> (getNum (a, "volumeDb", settings.monitorVolumeDb)));
        if (has (a, "source")) { const auto m = getStr (a, "source"); settings.monitorSource = m == "broadcast" || m == "direct" ? m : "auto"; }
        eng.setMonitor (settings.monitorEnabled, settings.monitorVolumeDb, monitorSourceId (settings.monitorSource));
        saveSettings();
        auto o = okVar();
        put (o, "monitor", settingsVar()["monitor"]);
        return o;
    };
    sync["setParams"] = [this] (const var& a)
    {
        hlas::ChainParams p;
        if (! paramsFromVar (a["params"], p)) return fail ("bad_args", T ("Neplatné parametry zvuku.", "Invalid sound parameters."));
        current.profile.params = p;
        eng.setParams (p);
        dirty = juce::JSON::toString (paramsToVar (p), true) != savedParamsKey;
        auto o = okVar();
        put (o, "params", paramsToVar (p)); put (o, "dirty", dirty);
        return o;
    };
    sync["setBypass"] = [this] (const var& a) { bypass = getBool (a, "on", false); eng.setBypass (bypass); auto o = okVar(); put (o, "bypass", bypass); return o; };
    sync["setMute"] = [this] (const var& a) { mute = getBool (a, "on", false); eng.setMute (mute); auto o = okVar(); put (o, "mute", mute); return o; };
    sync["setPtt"] = [this] (const var& a)
    {
        const bool was = settings.pttEnabled;
        settings.pttEnabled = getBool (a, "enabled", settings.pttEnabled);
        pttDown = getBool (a, "down", pttDown);
        eng.setPtt (settings.pttEnabled, pttDown);
        if (was != settings.pttEnabled) saveSettings();
        auto o = okVar();
        put (o, "ptt", settingsVar()["ptt"]);
        return o;
    };
    sync["setSettings"] = [this] (const var& a)
    {
        if (has (a, "duckDb")) { settings.duckDb = juce::jlimit (-30.0f, 0.0f, static_cast<float> (getNum (a, "duckDb", -8))); eng.soundboard().setDuckDb (settings.duckDb); }
        if (has (a, "hotkeys") && a["hotkeys"].getDynamicObject() != nullptr) settings.hotkeys = a["hotkeys"];
        if (has (a, "firstRun")) settings.firstRun = getBool (a, "firstRun", true);
        if (has (a, "language"))
        {
            const auto l = getStr (a, "language");
            settings.language = (l == "cs" || l == "en") ? l : juce::String();
            applyLanguage();
        }
        saveSettings();
        if (has (a, "hotkeys") && onSystemSettingsChanged) onSystemSettingsChanged();
        auto o = okVar();
        put (o, "settings", settingsVar());
        return o;
    };

    // ---- profiles
    sync["profiles.list"] = [this] (const var&) { auto o = okVar(); put (o, "profiles", profilesListVar()); put (o, "currentId", current.id); return o; };
    sync["profiles.load"] = [this] (const var& a)
    {
        StoredProfile sp;
        if (! store.loadProfile (getStr (a, "id"), sp)) return fail ("not_found", T ("Profil se nepodařilo načíst.", "Could not load the scene."));
        activate (sp);
        auto o = okVar(); put (o, "profile", profileVar (current));
        return o;
    };
    sync["profiles.save"] = [this] (const var&)
    {
        if (! store.saveProfile (current)) return fail ("write_failed", T ("Profil se nepodařilo uložit.", "Could not save the scene."));
        dirty = false;
        savedParamsKey = juce::JSON::toString (paramsToVar (current.profile.params), true);
        auto o = okVar(); put (o, "profile", profileVar (current));
        return o;
    };
    sync["profiles.saveAs"] = [this] (const var& a)
    {
        const auto name = getStr (a, "name").trim();
        if (name.isEmpty()) return fail ("bad_args", T ("Zadej název profilu.", "Enter a scene name."));
        StoredProfile sp = current;
        sp.profile.name = name.toStdString();
        sp.profile.kind = kindFrom (getStr (a, "kind"), sp.profile.kind);
        sp.profile.createdIso = Storage::nowIso().toStdString();
        sp.id = store.uniqueIdForName (name);
        if (! store.saveProfile (sp)) return fail ("write_failed", T ("Profil se nepodařilo uložit.", "Could not save the scene."));
        activate (sp);
        auto o = okVar(); put (o, "profile", profileVar (current));
        return o;
    };
    sync["profiles.delete"] = [this] (const var& a)
    {
        const auto id = getStr (a, "id");
        if (! store.deleteProfile (id)) return fail ("not_found", T ("Profil se nepodařilo smazat.", "Could not delete the scene."));
        if (id == current.id)
        {
            store.ensureDefaultProfiles();  // never leave the app without any profile
            auto all = store.listProfiles();
            if (! all.empty()) activate (all.front());
        }
        auto o = okVar(); put (o, "profiles", profilesListVar()); put (o, "currentId", current.id);
        return o;
    };
    sync["profiles.rename"] = [this] (const var& a)
    {
        const auto id = getStr (a, "id"), name = getStr (a, "name").trim();
        StoredProfile sp;
        if (name.isEmpty() || ! store.loadProfile (id, sp)) return fail ("bad_args", T ("Profil nelze přejmenovat.", "The scene can't be renamed."));
        sp.profile.name = name.toStdString();
        const bool sameStem = juce::File::createLegalFileName (name).trim() == id;
        if (! sameStem) sp.id = store.uniqueIdForName (name);
        if (! store.saveProfile (sp)) return fail ("write_failed", T ("Profil se nepodařilo uložit.", "Could not save the scene."));
        if (sp.id != id) store.deleteProfile (id);
        if (id == current.id) { current.id = sp.id; current.profile.name = sp.profile.name; settings.currentProfileId = sp.id; saveSettings(); }
        auto o = okVar(); put (o, "profile", profileVar (sp));
        return o;
    };
    sync["profiles.exportPath"] = [this] (const var& a)
    {
        const auto f = store.profileFile (getStr (a, "id"));
        if (! f.existsAsFile()) return fail ("not_found", T ("Scéna neexistuje.", "The scene does not exist."));
        auto o = okVar(); put (o, "path", f.getFullPathName());
        return o;
    };
    sync["profiles.import"] = [this] (const var& a)
    {
        StoredProfile sp;
        if (! store.importProfile (juce::File (getStr (a, "path")), sp)) return fail ("bad_file", T ("Soubor není platný profil Hlasivky.", "The file isn't a valid Hlasivka scene."));
        auto o = okVar(); put (o, "profile", profileVar (sp));
        return o;
    };

    auto pick = [this] (const var& a, Done done)
    {
        const auto kind = getStr (a, "kind", "audio");
        const bool profile = kind == "profile";
        chooser = std::make_unique<juce::FileChooser> (profile ? T ("Vyber profil", "Pick a scene") : T ("Vyber zvukový soubor", "Pick a sound file"), juce::File(),
                                                       profile ? "*.json" : "*.wav;*.mp3;*.flac;*.ogg");
        auto flag = alive;
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [flag, done] (const juce::FileChooser& fc)
                              {
                                  if (! flag->load()) return;
                                  auto o = okVar();
                                  put (o, "path", fc.getResult().getFullPathName());
                                  done (o);
                              });
    };
    async["pickFile"] = pick;
    async["pads.pickFile"] = [pick] (const var&, Done done) { pick (newObj(), std::move (done)); };

    // ---- calibration
    sync["calib.begin"] = [this] (const var& a)
    {
        calibKind = kindFrom (getStr (a, "kind"), hlas::ProfileKind::Speaking);
        calibrator.begin (eng.sampleRate(), calibKind, current.profile.params);
        calibActive = true; hasCalibResult = false; calibStep = -1;
        auto o = okVar();
        juce::StringArray s; for (auto* n : kStepNames) s.add (n);
        put (o, "steps", strArray (s));
        return o;
    };
    sync["calib.startStep"] = [this] (const var& a)
    {
        const int idx = stepIndex (a["step"]);
        if (! calibActive || idx < 0) return fail ("bad_state", T ("Nejdřív spusť kalibraci.", "Start the calibration first."));
        if (openDevices && ! eng.info().running) return fail ("no_audio", T ("Mikrofon neběží, zkontroluj zvuková zařízení.", "The mic isn't running, check your audio devices."));
        calibrator.clearStep (static_cast<hlas::CalibStep> (idx));
        calibStep = idx;
        eng.recorder().beginCapture();
        auto o = okVar(); put (o, "step", kStepNames[idx]);
        return o;
    };
    async["calib.stopStep"] = [this] (const var&, Done done)
    {
        if (! calibActive || calibStep < 0 || ! eng.recorder().capturing()) { done (fail ("bad_state", T ("Žádný krok se nenahrává.", "No step is recording."))); return; }
        const int idx = calibStep;
        calibStep = -1;
        auto samples = std::make_shared<std::vector<float>> (eng.recorder().endCapture());
        auto rep = std::make_shared<hlas::StepReport>();
        runBg ([this, idx, samples, rep]
               {
                   const auto step = static_cast<hlas::CalibStep> (idx);
                   calibrator.addAudio (step, samples->data(), samples->size());
                   *rep = calibrator.finishStep (step);
               },
               [idx, rep, done]
               {
                   auto o = okVar();
                   put (o, "step", kStepNames[idx]);
                   auto r = newObj();
                   put (r, "ok", rep->ok); put (r, "messageCs", juce::String::fromUTF8 (rep->messageCs.c_str()));
                   auto m = newObj();
                   for (auto& kv : rep->metrics) put (m, kv.first.c_str(), kv.second);
                   put (r, "metrics", m);
                   put (o, "report", r);
                   done (o);
               });
    };
    async["calib.compute"] = [this] (const var&, Done done)
    {
        if (! calibActive) { done (fail ("bad_state", T ("Nejdřív spusť kalibraci.", "Start the calibration first."))); return; }
        auto res = std::make_shared<hlas::CalibrationResult>();
        runBg ([this, res] { *res = calibrator.compute(); },
              [this, res, done]
              {
                  calibResult = *res;
                  hasCalibResult = true;
                  auto o = okVar();
                  put (o, "params", paramsToVar (res->params));
                  juce::Array<var> ex;
                  for (auto& s : res->explanationCs) ex.add (juce::String::fromUTF8 (s.c_str()));
                  put (o, "explanation", var (ex));
                  put (o, "metrics", metricsVar (res->m));
                  put (o, "hasNoiseProfile", ! res->noiseProfile.empty());
                  done (o);
              });
    };
    sync["calib.apply"] = [this] (const var& a)
    {
        if (! hasCalibResult) return fail ("bad_state", T ("Kalibrace ještě nemá výsledek.", "The calibration has no result yet."));
        const auto name = getStr (a, "name", "Kalibrace").trim();
        StoredProfile sp;
        sp.profile.name = (name.isEmpty() ? juce::String ("Kalibrace") : name).toStdString();
        sp.profile.kind = kindFrom (getStr (a, "kind"), calibKind);
        sp.profile.params = calibResult.params;
        if (a.hasProperty ("params"))  // the scene's own tweaks on top of the calibration (UI sends the final params)
        {
            hlas::ChainParams p = calibResult.params;
            if (paramsFromVar (a["params"], p)) sp.profile.params = p;
        }
        sp.profile.createdIso = Storage::nowIso().toStdString();
        sp.noiseProfile = calibResult.noiseProfile;
        sp.id = store.uniqueIdForName (juce::String::fromUTF8 (sp.profile.name.c_str()));
        if (! store.saveProfile (sp)) return fail ("write_failed", T ("Profil se nepodařilo uložit.", "Could not save the scene."));
        activate (sp);
        calibActive = false;
        auto o = okVar(); put (o, "profile", profileVar (current));
        emitState();
        return o;
    };
    sync["calib.cancel"] = [this] (const var&)
    {
        if (eng.recorder().capturing()) eng.recorder().endCapture();
        calibActive = false; calibStep = -1; hasCalibResult = false;
        return okVar();
    };

    // ---- coach
    sync["coach.start"] = [this] (const var& a)
    {
        if (openDevices && ! eng.info().running) return fail ("no_audio", T ("Mikrofon neběží, zkontroluj zvuková zařízení.", "The mic isn't running, check your audio devices."));
        coachExercise = getStr (a, "exercise");
        coachTarget = getNum (a, "targetMidi", 0.0);
        if (coachExercise.isEmpty()) return fail ("bad_args", "Chybí cvičení.");
        eng.recorder().beginCapture();
        return okVar();
    };
    async["coach.stop"] = [this, bestsVar] (const var&, Done done)
    {
        if (coachExercise.isEmpty() || ! eng.recorder().capturing()) { done (fail ("bad_state", "Cvičení neběží.")); return; }
        const auto ex = coachExercise;
        const auto target = coachTarget;
        coachExercise = {};
        auto samples = std::make_shared<std::vector<float>> (eng.recorder().endCapture());
        auto track = std::make_shared<std::vector<hlas::PitchFrame>>();
        const double sr = eng.sampleRate();
        runBg ([samples, track, sr] { *track = hlas::PitchDetector::track (samples->data(), samples->size(), sr); },
               [this, ex, target, track, done, bv = bestsVar]
               {
                   auto r = coachFinish (ex, target, *track);
                   auto o = okVar();
                   if (! static_cast<bool> (r["ok"]) && r.hasProperty ("error")) { done (r); return; }
                   put (o, "result", r);
                   put (o, "newBests", r.hasProperty ("newBests") ? r["newBests"] : var (juce::Array<var>()));
                   put (o, "bests", bv());
                   done (o);
               });
    };
    sync["coach.history"] = [this, bestsVar] (const var&)
    {
        auto o = okVar();
        put (o, "sessions", parseJsonVar (hlas::coach::sessionsToJson (history))["sessions"]);
        bests.weekSessions = hlas::coach::countWeekSessions (history, Storage::nowIso().toStdString());
        put (o, "bests", bestsVar());
        if (baseline.ok)
        {
            auto bl = newObj();
            put (bl, "medianHz", baseline.medianHz); put (bl, "sdSemitones", baseline.sdSemitones); put (bl, "rangeSemitones", baseline.rangeSemitones);
            put (o, "baseline", bl);
        }
        else
            put (o, "baseline", var());
        return o;
    };
    sync["coach.setBaseline"] = [this] (const var&)
    {
        if (! lastT1.ok) return fail ("no_t1", "Nejdřív dokonči cvičení T1 (mluvní výška).");
        baseline = lastT1;
        store.saveBaseline (baseline);
        auto bl = newObj();
        put (bl, "medianHz", baseline.medianHz); put (bl, "sdSemitones", baseline.sdSemitones); put (bl, "rangeSemitones", baseline.rangeSemitones);
        auto o = okVar(); put (o, "baseline", bl);
        return o;
    };

    // ---- pads
    sync["pads.add"] = [this] (const var& a)
    {
        const juce::File src (getStr (a, "filePath"));
        if (! src.existsAsFile()) return fail ("not_found", T ("Soubor neexistuje.", "The file does not exist."));
        juce::File dest = src;
        if (! src.isAChildOf (store.soundsDir()))
        {
            dest = store.soundsDir().getNonexistentChildFile (src.getFileNameWithoutExtension(), src.getFileExtension(), false);
            if (! src.copyFileTo (dest)) return fail ("copy_failed", T ("Soubor se nepodařilo zkopírovat do složky aplikace.", "Could not copy the file into the app folder."));
        }
        PadConfig cfg;
        cfg.file = dest.getFullPathName();
        cfg.name = getStr (a, "name", src.getFileNameWithoutExtension());
        cfg.colour = static_cast<int> (eng.soundboard().pads().size() % 16);
        juce::String err;
        const auto id = eng.soundboard().add (cfg, false, err);
        if (id.isEmpty()) return fail ("add_failed", err);
        persistPads();
        auto o = okVar();
        for (auto& p : eng.soundboard().pads()) if (p.id == id) put (o, "pad", padVar (p));
        return o;
    };
    sync["pads.update"] = [this] (const var& a)
    {
        const auto id = getStr (a, "id");
        for (auto p : eng.soundboard().pads())
        {
            if (p.id != id) continue;
            auto merged = p.toVar();
            if (auto* src = a.getDynamicObject())
                for (auto& kv : src->getProperties()) merged.getDynamicObject()->setProperty (kv.name, kv.value);
            auto n = PadConfig::fromVar (merged);
            n.id = p.id;
            eng.soundboard().update (n);
            persistPads();
            if (has (a, "hotkey") && onSystemSettingsChanged) onSystemSettingsChanged();
            auto o = okVar(); put (o, "pad", padVar (n));
            return o;
        }
        return fail ("not_found", T ("Zvuk neexistuje.", "The sound does not exist."));
    };
    sync["pads.remove"] = [this] (const var& a)
    {
        const auto id = getStr (a, "id");
        juce::File file;
        for (auto& p : eng.soundboard().pads()) if (p.id == id) file = juce::File (p.file);
        if (! eng.soundboard().remove (id)) return fail ("not_found", T ("Zvuk neexistuje.", "The sound does not exist."));
        bool shared = false;
        for (auto& p : eng.soundboard().pads()) shared = shared || juce::File (p.file) == file;
        if (! shared && file.isAChildOf (store.soundsDir())) file.deleteFile();
        persistPads();
        auto o = okVar(); put (o, "pads", padsVar());
        return o;
    };
    sync["pads.play"] = [this] (const var& a) { return eng.soundboard().play (getStr (a, "id")) ? okVar() : fail ("not_found", T ("Zvuk neexistuje.", "The sound does not exist.")); };
    sync["pads.stopAll"] = [this] (const var&) { eng.soundboard().stopAll(); return okVar(); };

    // ---- misc
    sync["replay.save"] = [this] (const var&)
    {
        const auto f = store.replaysDir().getChildFile ("Hlasivka-" + juce::Time::getCurrentTime().formatted ("%Y-%m-%d-%H%M%S") + ".wav");
        juce::String err;
        if (! eng.recorder().saveReplay (f, err)) return fail ("replay_failed", err);
        auto o = okVar(); put (o, "path", f.getFullPathName());
        return o;
    };
    sync["openLink"] = [] (const var& a)  // only VB-Audio pages (the shop for CABLE A+B)
    {
        const auto url = a["url"].toString();
        const auto host = url.fromFirstOccurrenceOf ("https://", false, false).upToFirstOccurrenceOf ("/", false, false).toLowerCase();
        const bool allowed = url.startsWith ("https://") && (host == "vb-audio.com" || host.endsWith (".vb-audio.com") || host == "vb-cable.com");
        if (allowed) juce::URL (url).launchInDefaultBrowser();
        auto* o = new juce::DynamicObject();
        o->setProperty ("ok", allowed);
        return juce::var (o);
    };
    sync["openFolder"] = [this] (const var& a)
    {
        const auto w = getStr (a, "which", "data");
        auto d = w == "replays" ? store.replaysDir() : w == "sounds" ? store.soundsDir() : w == "profiles" ? store.profilesDir() : store.dir();
        d.createDirectory();
        d.startAsProcess();
        return okVar();
    };
    // ---- sound test (record raw + processed, play back either, compare)
    sync["test.record"] = [this] (const var& a)
    {
        if (openDevices && ! eng.info().running) return fail ("no_audio", T ("Mikrofon neběží, zkontroluj zvuková zařízení.", "The mic isn't running, check your audio devices."));
        eng.testRecord (juce::jlimit (1.0, 15.0, getNum (a, "seconds", 8)));
        return okVar();
    };
    sync["test.play"] = [this] (const var& a) { eng.testPlay (getStr (a, "which", "processed") != "raw"); return okVar(); };
    sync["test.stop"] = [this] (const var&) { eng.testStop(); return okVar(); };
    sync["test.status"] = [this] (const var&)
    {
        auto o = okVar();
        const int st = eng.testState();
        put (o, "state", st == AudioEngine::testRecording ? "recording" : st == AudioEngine::testPlaying ? "playing" : "idle");
        put (o, "positionS", eng.testPositionS()); put (o, "lengthS", eng.testLengthS());
        return o;
    };
    sync["test.analyze"] = [this] (const var&)
    {
        if (eng.testState() != AudioEngine::testIdle || eng.testLengthS() <= 0.2) return fail ("no_take", T ("Nejdřív nahraj ukázku.", "Record a take first."));
        const auto n = static_cast<size_t> (eng.testLengthS() * eng.sampleRate());
        const auto frame = static_cast<size_t> (0.02 * eng.sampleRate());
        auto analyze = [&] (const std::vector<float>& x)
        {
            std::vector<float> rms, peaks;
            for (size_t i = 0; i + frame <= n; i += frame)
            {
                double e = 0; float pk = 0;
                for (size_t k = i; k < i + frame; ++k) { e += x[k] * x[k]; pk = juce::jmax (pk, std::abs (x[k])); }
                rms.push_back (static_cast<float> (10.0 * std::log10 (e / frame + 1e-12)));
                peaks.push_back (pk);
            }
            auto pct = [] (std::vector<float> v, double q) { if (v.empty()) return -120.0f; std::sort (v.begin(), v.end()); return v[static_cast<size_t> (q * (v.size() - 1))]; };
            const float noise = pct (rms, 0.10), voice = pct (rms, 0.90);
            juce::Array<var> env;  // 240 points of peak envelope for the waveform
            const size_t seg = juce::jmax<size_t> (1, peaks.size() / 240);
            for (size_t i = 0; i < peaks.size(); i += seg)
            {
                float m = 0; for (size_t k = i; k < juce::jmin (peaks.size(), i + seg); ++k) m = juce::jmax (m, peaks[k]);
                env.add (m);
            }
            auto r = newObj();
            put (r, "noiseDb", noise); put (r, "voiceDb", voice); put (r, "snrDb", voice - noise);
            float pk = 0; for (size_t k = 0; k < n; ++k) pk = juce::jmax (pk, std::abs (x[k]));
            put (r, "peakDb", pk > 1e-6f ? 20.0f * std::log10 (pk) : -120.0f);
            put (r, "envelope", var (env));
            return r;
        };
        auto o = okVar();
        put (o, "raw", analyze (eng.testRaw())); put (o, "processed", analyze (eng.testProcessed()));
        put (o, "lengthS", eng.testLengthS());
        return o;
    };

    // ---- mixer
    sync["mixer.set"] = [this] (const var& a)
    {
        eng.setMixer (mixerFrom (a, eng.mixer()));
        settings.mixer = mixerVar (eng.mixer());
        saveSettings();
        auto o = okVar(); put (o, "mixer", settings.mixer);
        const auto in = eng.info();
        put (o, "mediaOpen", in.mediaOpen); put (o, "chatOpen", in.chatOpen);
        applyMutes();
        return o;
    };

    // Applications that currently play audio (for the Media / Chat "capture an app" pickers).
    async["mixer.apps"] = [this] (const var&, Done done)
    {
        auto apps = std::make_shared<std::vector<procloop::App>>();
        runBg ([apps] { *apps = procloop::listApps(); },
               [apps, done]
               {
                   juce::Array<var> a;
                   for (auto& x : *apps) { auto o = newObj(); put (o, "exe", juce::String::fromUTF8 (x.exe.c_str())); put (o, "active", x.active); a.add (o); }
                   auto r = okVar();
                   put (r, "apps", var (a));
                  #if JUCE_WINDOWS
                   put (r, "supported", true);
                  #else
                   put (r, "supported", false);
                  #endif
                   done (r);
               });
    };
    // ---- system integration (Windows)
    auto sysReply = [this]
    {
        auto o = okVar();
        put (o, "autostart", settings.autostart); put (o, "tray", settings.trayOnClose); put (o, "globalHotkeys", settings.globalHotkeys); put (o, "startupSound", settings.startupSound);
           #if JUCE_WINDOWS
        put (o, "supported", true);
   #else
        put (o, "supported", false);
   #endif
        return o;
    };
    sync["system.get"] = [sysReply] (const var&) { return sysReply(); };
    sync["system.setAutostart"] = [this, sysReply] (const var& a)
    {
       #if JUCE_WINDOWS
        const bool on = getBool (a, "on", false);
        const juce::String key = "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run\\Hlasivka";
        const auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName();
        const bool okReg = on ? juce::WindowsRegistry::setValue (key, "\"" + exe + "\" --minimized") : (juce::WindowsRegistry::deleteValue (key), true);
        if (! okReg) return fail ("registry", T ("Nepodařilo se zapsat automatické spouštění do registru.", "Could not write autostart to the registry."));
        settings.autostart = on;
        saveSettings();
        return sysReply();
       #else
        juce::ignoreUnused (a);
        return fail ("unsupported", T ("Automatické spouštění je jen ve Windows verzi.", "Autostart is only in the Windows version."));
       #endif
    };
    sync["system.setTray"] = [this, sysReply] (const var& a)
    {
        settings.trayOnClose = getBool (a, "on", true); saveSettings();
        if (onSystemSettingsChanged) onSystemSettingsChanged();
        return sysReply();
    };
    sync["system.setStartupSound"] = [this, sysReply] (const var& a)
    {
        settings.startupSound = getBool (a, "on", true); saveSettings();
        return sysReply();
    };
    sync["system.setGlobalHotkeys"] = [this, sysReply] (const var& a)
    {
        settings.globalHotkeys = getBool (a, "on", false); saveSettings();
        if (onSystemSettingsChanged) onSystemSettingsChanged();
        return sysReply();
    };
    sync["system.repairAudio"] = [this] (const var&)
    {
        // A virtual cable picked as mic or headphones is the usual cause of silence or echo: fall back to real devices.
        if (AudioEngine::isVirtualDevice (settings.inputDevice)) settings.inputDevice = {};
        if (AudioEngine::isVirtualDevice (settings.monitorDevice)) settings.monitorDevice = {};
        if (! AudioEngine::isVirtualDevice (settings.broadcastDevice)) settings.broadcastDevice = {};  // re-detect the cable
        settings.lowLatency = false;  // plain shared mode always opens
        auto r = sync["setDevices"] (newObj());
        if (r.getDynamicObject() != nullptr && (bool) r["ok"])
            put (r, "messageCs", eng.vbCableDetected() ? T ("Hotovo: mikrofon a sluchátka jsou skutečná zařízení a virtuální mikrofon Hlasivka Mic běží.", "Done: your real mic and headphones are in use and the Hlasivka Mic virtual mic is running.") : T ("Mikrofon a sluchátka jsou nastavené, ale virtuální mikrofon chybí. Nastav ho tlačítkem výš.", "Mic and headphones are set, but the virtual mic is missing. Set it up with the button above."));
        return r;
    };

    async["system.installCable"] = [this] (const var& a, Done done)
    {
        const bool ab = getBool (a, "ab", false);
        auto err = std::make_shared<juce::String>();
        auto abMissing = std::make_shared<bool> (false);
        auto flag = alive;
        runBg ([this, ab, err, abMissing, flag]
               {
                   *err = CableSetup::installBlocking (ab, [this, flag] (const juce::String& stage)
                   {
                       juce::MessageManager::callAsync ([this, flag, stage] { if (flag->load()) toast ("info", stage); });
                   }, abMissing.get());
               },
               [this, err, abMissing, done]
               {
                   if (err->isNotEmpty()) { done (fail ("cable_install", *err)); return; }
                   auto r = sync["system.repairAudio"] (newObj());
                   put (r, "abMissing", *abMissing);
                   put (r, "messageCs", *abMissing
                            ? T ("Virtuální mikrofon „Hlasivka Mic“ je hotový. Média a Chat ale potřebují VB-CABLE A+B, který VB-Audio dává až po daru (osobní odkaz). Stáhni ho, nech zip ve Stažených a klikni znovu.",
                                 "The virtual mic \"Hlasivka Mic\" is ready. Media and Chat need VB-CABLE A+B, which VB-Audio only gives out after a donation (a personal link). Download it, leave the zip in Downloads and click again.")
                            : T ("Hotovo! Virtuální mikrofon „Hlasivka Mic“ je připravený. V Discordu ho vyber jako vstup.",
                                 "Done! The virtual mic \"Hlasivka Mic\" is ready. Pick it as the input in Discord."));
                   done (r);
               });
    };

    // ---- updates: GitHub Releases of Drayven113/hlasivka (tag vX.Y.Z with a Hlasivka-Setup.exe asset)
    async["update.check"] = [this] (const var&, Done done)
    {
        auto res = std::make_shared<var> (okVar());
        runBg ([res]
               {
                   const auto text = juce::URL ("https://api.github.com/repos/Drayven113/hlasivka/releases/latest")
                                         .readEntireTextStream (false);
                   const auto rel = juce::JSON::parse (text);
                   const auto tag = rel["tag_name"].toString().trimCharactersAtStart ("vV");
                   auto num = [] (const juce::String& v) { auto p = juce::StringArray::fromTokens (v, ".", ""); return p[0].getIntValue() * 1000000 + p[1].getIntValue() * 1000 + p[2].getIntValue(); };
                   juce::String url;
                   if (auto* assets = rel["assets"].getArray())
                       for (auto& as : *assets)
                           if (as["name"].toString().endsWithIgnoreCase ("Setup.exe")) url = as["browser_download_url"].toString();
                   put (*res, "available", tag.isNotEmpty() && url.isNotEmpty() && num (tag) > num (hlas::versionString()));
                   put (*res, "version", tag); put (*res, "url", url); put (*res, "notes", rel["body"].toString());
               },
               [this, res, done]
               {
                   if ((bool) (*res)["available"]) updateUrl = (*res)["url"].toString();
                   done (*res);
               });
    };
    async["update.install"] = [this] (const var&, Done done)
    {
        if (updateUrl.isEmpty()) { done (fail ("no_update", T ("Žádná aktualizace není k dispozici.", "No update is available."))); return; }
        auto file = std::make_shared<juce::File> (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Hlasivka-Setup-update.exe"));
        auto okFlag = std::make_shared<bool> (false);
        const auto url = updateUrl;
        runBg ([file, okFlag, url]
               {
                   juce::MemoryBlock mb;
                   if (auto in = juce::URL (url).createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress).withConnectionTimeoutMs (15000)))
                       if (in->readIntoMemoryBlock (mb) > 100000) *okFlag = file->replaceWithData (mb.getData(), mb.getSize());
               },
               [file, okFlag, done]
               {
                   if (! *okFlag) { done (fail ("download_failed", T ("Stažení aktualizace se nepovedlo.", "Downloading the update failed."))); return; }
                   // Silent install; the installer closes us, replaces the exe and starts the new version.
                   if (! file->startAsProcess ("/SILENT /SUPPRESSMSGBOXES /NORESTART /CLOSEAPPLICATIONS"))
                   { done (fail ("launch_failed", T ("Instalátor se nepodařilo spustit.", "Could not start the installer."))); return; }
                   done (okVar());
                   juce::Timer::callAfterDelay (500, [] { juce::JUCEApplicationBase::quit(); });
               });
    };

    sync["about"] = [] (const var&)
    {
        auto o = okVar();
        put (o, "name", "Hlasivka"); put (o, "version", juce::String (hlas::versionString()));
        juce::Array<var> libs;
        auto lib = [&] (const char* n, const char* l, const char* u)
        {
            auto e = newObj(); put (e, "name", n); put (e, "licence", l); put (e, "url", u); libs.add (e);
        };
        lib ("RNNoise", "BSD 3-Clause", "https://gitlab.xiph.org/xiph/rnnoise");
        lib ("libebur128", "MIT", "https://github.com/jiixyj/libebur128");
        lib ("Signalsmith Stretch", "MIT", "https://github.com/Signalsmith-Audio/signalsmith-stretch");
        lib ("JUCE (Starter)", "JUCE Starter licence", "https://juce.com");
        lib ("VB-CABLE", "donationware", "https://vb-cable.com");
        put (o, "libraries", var (libs));
        return o;
    };
}
