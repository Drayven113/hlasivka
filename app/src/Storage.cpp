#include "Storage.h"

#include <hlas/json.h>

namespace
{
juce::String str (const juce::var& v, const char* k, const juce::String& d = {})
{
    return v.hasProperty (k) ? v[k].toString() : d;
}
double num (const juce::var& v, const char* k, double d)
{
    return v.hasProperty (k) && (v[k].isDouble() || v[k].isInt() || v[k].isInt64()) ? static_cast<double> (v[k]) : d;
}
bool flag (const juce::var& v, const char* k, bool d)
{
    return v.hasProperty (k) && v[k].isBool() ? static_cast<bool> (v[k]) : d;
}
juce::var obj() { return juce::var (new juce::DynamicObject()); }
}  // namespace

juce::var parseJsonVar (const std::string& text)
{
    juce::var out;
    return juce::JSON::parse (juce::String::fromUTF8 (text.c_str()), out).wasOk() ? out : juce::var();
}
std::string toJsonText (const juce::var& v) { return juce::JSON::toString (v, false).toStdString(); }

// ---------------------------------------------------------------- PadConfig / AppSettings
juce::var PadConfig::toVar() const
{
    auto o = obj();
    o.getDynamicObject()->setProperty ("id", id);
    o.getDynamicObject()->setProperty ("name", name);
    o.getDynamicObject()->setProperty ("file", file);
    o.getDynamicObject()->setProperty ("gainDb", gainDb);
    auto d = obj();
    d.getDynamicObject()->setProperty ("broadcast", toBroadcast);
    d.getDynamicObject()->setProperty ("monitor", toMonitor);
    o.getDynamicObject()->setProperty ("destinations", d);
    o.getDynamicObject()->setProperty ("loop", loop);
    o.getDynamicObject()->setProperty ("trimStartS", trimStartS);
    o.getDynamicObject()->setProperty ("trimEndS", trimEndS);
    o.getDynamicObject()->setProperty ("hotkey", hotkey);
    o.getDynamicObject()->setProperty ("colour", colour);
    return o;
}

PadConfig PadConfig::fromVar (const juce::var& v)
{
    PadConfig p;
    p.id = str (v, "id"); p.name = str (v, "name"); p.file = str (v, "file"); p.hotkey = str (v, "hotkey");
    p.gainDb = juce::jlimit (-36.0f, 12.0f, static_cast<float> (num (v, "gainDb", 0.0)));
    if (v.hasProperty ("destinations"))
    {
        p.toBroadcast = flag (v["destinations"], "broadcast", true);
        p.toMonitor = flag (v["destinations"], "monitor", false);
    }
    p.loop = flag (v, "loop", false);
    p.trimStartS = juce::jmax (0.0, num (v, "trimStartS", 0.0));
    p.trimEndS = num (v, "trimEndS", 0.0);
    p.colour = juce::jlimit (0, 15, static_cast<int> (num (v, "colour", 0)));
    return p;
}

juce::var AppSettings::toVar() const
{
    auto o = obj();
    auto* d = o.getDynamicObject();
    d->setProperty ("version", 1);
    d->setProperty ("inputDevice", inputDevice);
    d->setProperty ("monitorDevice", monitorDevice);
    d->setProperty ("broadcastDevice", broadcastDevice);
    d->setProperty ("inputChannel", inputChannel);
    d->setProperty ("bufferSamples", bufferSamples);
    d->setProperty ("lowDelay", lowLatency);
    d->setProperty ("monitorEnabled", monitorEnabled);
    d->setProperty ("monitorVolumeDb", monitorVolumeDb);
    d->setProperty ("monitorSource", monitorSource);
    d->setProperty ("duckDb", duckDb);
    d->setProperty ("pttEnabled", pttEnabled);
    d->setProperty ("currentProfileId", currentProfileId);
    d->setProperty ("firstRun", firstRun);
    d->setProperty ("autostart", autostart);
    d->setProperty ("startupSound", startupSound);
    d->setProperty ("trayOnClose", trayOnClose);
    d->setProperty ("globalHotkeys", globalHotkeys);
    d->setProperty ("language", language);
    d->setProperty ("mixer", mixer);
    d->setProperty ("hotkeys", hotkeys);
    return o;
}

AppSettings AppSettings::fromVar (const juce::var& v)
{
    AppSettings s;
    s.inputDevice = str (v, "inputDevice"); s.monitorDevice = str (v, "monitorDevice");
    s.broadcastDevice = str (v, "broadcastDevice");
    s.inputChannel = juce::jlimit (-1, 63, static_cast<int> (num (v, "inputChannel", -1)));
    s.bufferSamples = juce::jlimit (0, 8192, static_cast<int> (num (v, "bufferSamples", 0)));
    s.lowLatency = flag (v, "lowDelay", true);
    s.monitorEnabled = flag (v, "monitorEnabled", false);
    s.monitorVolumeDb = juce::jlimit (-60.0f, 0.0f, static_cast<float> (num (v, "monitorVolumeDb", -6.0)));
    { const auto m = str (v, "monitorSource", "auto"); s.monitorSource = m == "broadcast" || m == "direct" ? m : "auto"; }
    s.duckDb = juce::jlimit (-30.0f, 0.0f, static_cast<float> (num (v, "duckDb", -8.0)));
    s.pttEnabled = flag (v, "pttEnabled", false);
    s.currentProfileId = str (v, "currentProfileId");
    s.firstRun = flag (v, "firstRun", true);
    s.autostart = flag (v, "autostart", false);
    s.startupSound = flag (v, "startupSound", true);
    s.trayOnClose = flag (v, "trayOnClose", true);
    s.globalHotkeys = flag (v, "globalHotkeys", false);
    s.language = str (v, "language");
    if (s.language != "cs" && s.language != "en") s.language = {};
    if (v.hasProperty ("mixer") && v["mixer"].getDynamicObject() != nullptr) s.mixer = v["mixer"];
    if (v.hasProperty ("hotkeys") && v["hotkeys"].getDynamicObject() != nullptr) s.hotkeys = v["hotkeys"];
    return s;
}

// ---------------------------------------------------------------- Storage
juce::File Storage::defaultRoot()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Hlasivka");
}

Storage::Storage (juce::File r) : root (std::move (r))
{
    for (auto d : { root, profilesDir(), soundsDir(), replaysDir(), coachDir() })
        d.createDirectory();
}

bool Storage::writeAtomic (const juce::File& f, const juce::String& text)
{
    f.getParentDirectory().createDirectory();
    juce::TemporaryFile tmp (f);  // sibling temp file, replaced over the target in one step
    return tmp.getFile().replaceWithText (text, false, false, "\n") && tmp.overwriteTargetFileWithTemporary();
}

juce::String Storage::nowIso()
{
    const auto now = juce::Time::getCurrentTime();
    return (now - juce::RelativeTime::seconds (now.getUTCOffsetSeconds())).formatted ("%Y-%m-%dT%H:%M:%SZ");
}

AppSettings Storage::loadSettings() const
{
    return AppSettings::fromVar (parseJsonVar (root.getChildFile ("settings.json").loadFileAsString().toStdString()));
}
bool Storage::saveSettings (const AppSettings& s) const
{
    return writeAtomic (root.getChildFile ("settings.json"), juce::JSON::toString (s.toVar(), false));
}

bool Storage::ensureDefaultProfiles()
{
    if (! profilesDir().findChildFiles (juce::File::findFiles, false, "*.json").isEmpty())
        return false;
    for (auto& p : hlas::builtinProfiles())
    {
        StoredProfile sp;
        sp.profile = p;
        sp.profile.createdIso = nowIso().toStdString();
        sp.id = uniqueIdForName (juce::String::fromUTF8 (p.name.c_str()));
        saveProfile (sp);
    }
    return true;
}

bool Storage::saveProfile (const StoredProfile& sp) const
{
    // profileToJson + an extra "noiseProfile" array (core ignores unknown keys on load).
    hlas::Json jr;
    if (! hlas::parseJson (hlas::profileToJson (sp.profile), jr)) return false;
    if (! sp.noiseProfile.empty())
    {
        auto& a = jr.set ("noiseProfile", hlas::Json::Arr);
        for (float v : sp.noiseProfile)
        {
            hlas::Json n; n.type = hlas::Json::Num; n.num = v;
            a.arr.push_back(n);
        }
    }
    std::string text;
    hlas::writeJson (text, jr, 0);
    return writeAtomic (profileFile (sp.id), juce::String::fromUTF8 (text.c_str()));
}

bool Storage::loadProfile (const juce::String& id, StoredProfile& out) const
{
    const auto f = profileFile (id);
    if (! f.existsAsFile()) return false;
    const auto text = f.loadFileAsString().toStdString();
    StoredProfile sp;
    sp.id = id;
    if (! hlas::profileFromJson (text, sp.profile)) return false;
    hlas::Json jr;
    if (hlas::parseJson (text, jr))
        if (auto* a = jr.find ("noiseProfile"); a != nullptr && a->type == hlas::Json::Arr)
            for (auto& n : a->arr)
                if (n.type == hlas::Json::Num) sp.noiseProfile.push_back (static_cast<float> (n.num));
    out = std::move (sp);
    return true;
}

std::vector<StoredProfile> Storage::listProfiles() const
{
    std::vector<StoredProfile> v;
    auto files = profilesDir().findChildFiles (juce::File::findFiles, false, "*.json");
    files.sort();
    for (auto& f : files)
        if (StoredProfile sp; loadProfile (f.getFileNameWithoutExtension(), sp)) v.push_back (std::move (sp));
    return v;
}

bool Storage::deleteProfile (const juce::String& id) const { return profileFile (id).deleteFile(); }

juce::String Storage::uniqueIdForName (const juce::String& name) const
{
    auto base = juce::File::createLegalFileName (name.trim()).trim();
    if (base.isEmpty()) base = "Profil";
    auto id = base;
    for (int i = 2; profileFile (id).exists(); ++i) id = base + " " + juce::String (i);
    return id;
}

bool Storage::importProfile (const juce::File& src, StoredProfile& out) const
{
    if (! src.existsAsFile()) return false;
    const auto text = src.loadFileAsString().toStdString();
    StoredProfile sp;
    if (! hlas::profileFromJson (text, sp.profile)) return false;
    if (hlas::Json jr; hlas::parseJson (text, jr))
        if (auto* a = jr.find ("noiseProfile"); a != nullptr && a->type == hlas::Json::Arr)
            for (auto& n : a->arr) if (n.type == hlas::Json::Num) sp.noiseProfile.push_back (static_cast<float> (n.num));
    if (sp.profile.name.empty()) sp.profile.name = src.getFileNameWithoutExtension().toStdString();
    sp.id = uniqueIdForName (juce::String::fromUTF8 (sp.profile.name.c_str()));
    if (! saveProfile (sp)) return false;
    out = std::move (sp);
    return true;
}

std::vector<PadConfig> Storage::loadPads() const
{
    std::vector<PadConfig> v;
    const auto j = parseJsonVar (root.getChildFile ("pads.json").loadFileAsString().toStdString());
    if (auto* a = j.getArray())
        for (auto& e : *a) v.push_back (PadConfig::fromVar (e));
    return v;
}
bool Storage::savePads (const std::vector<PadConfig>& pads) const
{
    juce::Array<juce::var> a;
    for (auto& p : pads) a.add (p.toVar());
    return writeAtomic (root.getChildFile ("pads.json"), juce::JSON::toString (juce::var (a), false));
}

std::vector<hlas::coach::SessionRecord> Storage::loadHistory() const
{
    std::vector<hlas::coach::SessionRecord> v;
    hlas::coach::sessionsFromJson (coachDir().getChildFile ("history.json").loadFileAsString().toStdString(), v);
    return v;
}
bool Storage::saveHistory (const std::vector<hlas::coach::SessionRecord>& v) const
{
    return writeAtomic (coachDir().getChildFile ("history.json"), juce::String::fromUTF8 (hlas::coach::sessionsToJson (v).c_str()));
}
hlas::coach::PersonalBests Storage::loadBests() const
{
    hlas::coach::PersonalBests b;
    hlas::coach::bestsFromJson (coachDir().getChildFile ("bests.json").loadFileAsString().toStdString(), b);
    return b;
}
bool Storage::saveBests (const hlas::coach::PersonalBests& b) const
{
    return writeAtomic (coachDir().getChildFile ("bests.json"), juce::String::fromUTF8 (hlas::coach::bestsToJson (b).c_str()));
}
hlas::coach::SpeakingStats Storage::loadBaseline() const
{
    hlas::coach::SpeakingStats s;
    const auto j = parseJsonVar (coachDir().getChildFile ("baseline.json").loadFileAsString().toStdString());
    if (j.hasProperty ("medianHz"))
    {
        s.ok = true;
        s.medianHz = num (j, "medianHz", 0); s.sdSemitones = num (j, "sdSemitones", 0); s.rangeSemitones = num (j, "rangeSemitones", 0);
    }
    return s;
}
bool Storage::saveBaseline (const hlas::coach::SpeakingStats& s) const
{
    auto o = obj();
    o.getDynamicObject()->setProperty ("medianHz", s.medianHz);
    o.getDynamicObject()->setProperty ("sdSemitones", s.sdSemitones);
    o.getDynamicObject()->setProperty ("rangeSemitones", s.rangeSemitones);
    return writeAtomic (coachDir().getChildFile ("baseline.json"), juce::JSON::toString (o, false));
}
