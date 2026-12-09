// Persistent app data: settings, profiles, pads, coach history. Everything lives in
// <userApplicationDataDirectory>/Hlasivka. All writes are atomic (temp file + replace).
// Message-thread only.
#pragma once

#include <juce_core/juce_core.h>

#include <hlas/coach.h>
#include <hlas/profile_json.h>

struct PadConfig
{
    juce::String id, name, file, hotkey;
    float gainDb = 0.0f;
    bool toBroadcast = true, toMonitor = false, loop = false;
    double trimStartS = 0.0, trimEndS = 0.0;  // trimEndS <= 0 means "to the end"
    int colour = 0;

    juce::var toVar() const;
    static PadConfig fromVar (const juce::var& v);
};

struct AppSettings
{
    juce::String inputDevice, monitorDevice, broadcastDevice;  // empty = system default (broadcast: CABLE Input if present)
    int inputChannel = -1;                // -1 = average of L+R, k >= 0 = mono pick of channel k
    int bufferSamples = 0;                // 0 = smallest the device offers
    bool lowLatency = true;               // WASAPI low-latency shared mode (IAudioClient3), falls back to normal shared
    bool monitorEnabled = false;          // OFF by default: feedback risk with speakers
    float monitorVolumeDb = -6.0f;
    juce::String monitorSource = "auto";  // "auto" | "direct" | "broadcast"
    float duckDb = -8.0f;
    bool pttEnabled = false;
    juce::String currentProfileId;
    bool firstRun = true;
    bool autostart = false;               // HKCU Run entry (Windows)
    bool startupSound = true;             // whoosh while the loading window shows
    bool trayOnClose = true;              // closing the window hides it to the tray, the virtual mic keeps working
    juce::String language;                 // "cs", "en" or "" = follow the system
    bool globalHotkeys = false;           // register hotkeys system-wide (Windows)
    juce::var mixer { new juce::DynamicObject() };  // AudioEngine::Mixer fields, stored verbatim (Bridge clamps)
    juce::var hotkeys { new juce::DynamicObject() };  // action -> key string, stored verbatim

    juce::var toVar() const;
    static AppSettings fromVar (const juce::var& v);
};

struct StoredProfile
{
    juce::String id;                 // file stem in profiles/
    hlas::Profile profile;
    std::vector<float> noiseProfile; // optional Denoiser profile from calibration ("noiseProfile" in the JSON)
};

class Storage
{
public:
    explicit Storage (juce::File root);

    juce::File dir() const         { return root; }
    juce::File profilesDir() const { return root.getChildFile ("profiles"); }
    juce::File soundsDir() const   { return root.getChildFile ("sounds"); }
    juce::File replaysDir() const  { return root.getChildFile ("replays"); }
    juce::File coachDir() const    { return root.getChildFile ("coach"); }
    static juce::File defaultRoot();

    static bool writeAtomic (const juce::File& f, const juce::String& text);

    AppSettings loadSettings() const;
    bool saveSettings (const AppSettings&) const;

    // Writes the built-in profiles when profiles/ has none (first run). Returns true if it wrote them.
    bool ensureDefaultProfiles();
    std::vector<StoredProfile> listProfiles() const;
    bool loadProfile (const juce::String& id, StoredProfile& out) const;
    bool saveProfile (const StoredProfile&) const;
    bool deleteProfile (const juce::String& id) const;
    juce::File profileFile (const juce::String& id) const { return profilesDir().getChildFile (id + ".json"); }
    juce::String uniqueIdForName (const juce::String& name) const;
    bool importProfile (const juce::File& src, StoredProfile& out) const;  // parses, picks a free id, saves

    std::vector<PadConfig> loadPads() const;
    bool savePads (const std::vector<PadConfig>&) const;

    std::vector<hlas::coach::SessionRecord> loadHistory() const;
    bool saveHistory (const std::vector<hlas::coach::SessionRecord>&) const;
    hlas::coach::PersonalBests loadBests() const;
    bool saveBests (const hlas::coach::PersonalBests&) const;
    hlas::coach::SpeakingStats loadBaseline() const;
    bool saveBaseline (const hlas::coach::SpeakingStats&) const;

    static juce::String nowIso();  // 2026-12-07T10:00:00Z (UTC)

private:
    juce::File root;
};

juce::var parseJsonVar (const std::string& text);
std::string toJsonText (const juce::var& v);
