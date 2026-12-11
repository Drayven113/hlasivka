// Bridge: the contract between the web UI and the C++ engine. The UI calls hlas.call(method, argsObject) and gets a
// JSON object back (a Promise in JS); the engine pushes events that the UI subscribes to with hlas.on(event, cb).
//
// =====================================================================================================================
// CONVENTIONS
//   * Every reply is an object. Success: { ok: true, ...fields }. Failure: { ok: false, error: "code", messageCs: "..." }.
//     The UI shows messageCs (Czech) when it is present. Unknown method -> error "unknown_method".
//   * Missing args keep their current value (partial updates). dB values are numbers, times are seconds.
//   * "ChainParams" = the "params" object of a profile file (see core/src/profile_json.cpp, `io()`): input{gainDb},
//     gate{on,thresholdDb,rangeDb,attackMs,holdMs,releaseMs}, denoise{on,amount,spectralReductionDb},
//     deplosive{on,thresholdDb}, eq{on,hpfHz,lowShelf{freq,gainDb},bands[6]{on,freq,gainDb,q},highShelf{freq,gainDb}},
//     deesser{on,freqHz,thresholdDb,maxReductionDb}, comp{on,thresholdDb,ratio,kneeDb,attackMs,releaseMs,makeupDb},
//     saturation{on,driveDb,mix}, effects{pitch{on,semitones,formantSemitones,preserveFormant},
//     autotune{on,key,scale(0 chrom,1 major,2 minor),retuneMs,amount,humanize}, harmonizer{on,voices[2]{on,interval,gainDb}},
//     reverb{on,type(0 room,1 hall,2 plate),sizeS,damping,preDelayMs,mix}, voiceFx{type(0 none,1 robot,2 radio,
//     3 telephone,4 megaphone,5 bitcrush,6 demon),amount}}, limiter{on,ceilingDb,releaseMs}, output{gainDb(<=0),targetLufs},
//     macro{shape,intensity}. Values are clamped by the engine; the clamped params are returned by setParams.
//   * "Profile" = { id, name, kind("singing"|"speaking"|"stream"), createdIso, micNote, params:ChainParams,
//     hasNoiseProfile:bool }. `id` is the file stem and is stable until the profile is renamed.
//   * "Pad" = { id, name, file, gainDb, destinations{broadcast:bool,monitor:bool}, loop, trimStartS, trimEndS(0 = end),
//     hotkey:string, colour:int 0..15, playing:bool }. At most 24 pads, 8 concurrent voices.
//   * Events are emitted from a 30 Hz message-thread timer, never from the audio thread.
//
// METHODS                                   args                                    -> reply fields (besides ok)
// ---------------------------------------------------------------------------------------------------------------------
// ping                                      {}                                      version:string
// getState                                  {}                                      the State object (below)
// setDevices                                {input?:string, inputChannel?:int(-1 = L+R avg, k = mono pick),
//                                            monitorOutput?:string, broadcastOutput?:string("" = auto CABLE Input),
//                                            bufferSamples?:int(0 = smallest)}     state:State   (reopens the devices)
// setLowLatency                             {on:bool}  WASAPI exclusive           state:State
// setMonitor                                {enabled?:bool, volumeDb?:number(-60..0),
//                                            source?:"direct"|"broadcast"}          monitor:{enabled,volumeDb,source}
//                                            direct = "Přímý (nízká latence)", broadcast = "Jak tě slyší ostatní"
// setParams                                 {params:ChainParams}                    params:ChainParams (clamped), dirty:bool (differs from the saved scene)
// setBypass                                 {on:bool}  A/B: delay-compensated raw  bypass:bool
// setMute                                   {on:bool}  mutes the broadcast voice   mute:bool
// setPtt                                    {enabled?:bool, down?:bool} push-to-talk; the UI/OS-level key handler sends
//                                            down=true/false. enabled is persisted   ptt:{enabled,down}
// setSettings                               {duckDb?:number(-30..0), hotkeys?:{action:key}, firstRun?:bool}
//                                                                                   settings:Settings
// profiles.list                             {}                                      profiles:[{id,name,kind,hasNoiseProfile}], currentId
// profiles.load                             {id}                                    profile:Profile  (activates it live)
// profiles.save                             {}  writes the live params (and noise profile) over the current profile
//                                                                                   profile:Profile
// profiles.saveAs                           {name, kind?}                           profile:Profile (new id, becomes current)
// profiles.delete                           {id}   (deleting the current one loads the first remaining)
//                                                                                   profiles:[...], currentId
// profiles.rename                           {id, name}                              profile:Profile (id may change)
// profiles.exportPath                       {id}                                    path:string (the profile .json file)
// profiles.import                           {path}                                  profile:Profile (added, not activated)
// pickFile                                  {kind:"audio"|"profile"}  native file dialog   path:string ("" = cancelled)
// pads.pickFile                             {}  same as pickFile kind "audio"       path:string
// calib.begin                               {kind:"singing"|"speaking"|"stream"}    steps:["level","silence","reading",
//                                                                                    "sibilance","plosives","range"]
// calib.startStep                           {step:name|index}  records RAW input    step
// calib.stopStep                            {}                                      step, report:{ok,messageCs,metrics{}}
//                                            (a failed step has ok=false + a Czech retry hint; record it again)
// calib.compute                             {}  runs in the background              params:ChainParams, explanation:[string],
//                                                                                    metrics:{...Measurements}, hasNoiseProfile
// calib.apply                               {name, kind?}  saves + activates        profile:Profile
// calib.cancel                              {}
// coach.start                               {exercise:"S1"|"S2"|"S3"|"S6"|"S7"|"T1"|"T5", targetMidi?:number (S3)}
// coach.stop                                {}  scores in the background            result:{exercise, ...scores, score:0..100,
//                                            tier?:"miss"|"ok"|"good"|"great"}, newBests:["pitch","sustain","mpt","range"],
//                                            bests:{bestPitchScore,bestSustainSd,bestMptS,lowMidi,highMidi,weekSessions}
//                                            Result fields per exercise: S1 {pass,voicedS,longestBreakS}; S2 {lowMidi,highMidi,
//                                            lowHz,highHz,lowNote,highNote,cracks}; S3 {meanCents,sdCents,score,tier};
//                                            S6 {durationS,sdCents,driftCentsPerS,vibratoRateHz,vibratoExtentCents,hasVibrato};
//                                            S7 {mptS}; T1 {medianHz,sdSemitones,rangeSemitones}; T5 {sdRatio,rangeRatio}.
//                                            Every result also has ok:bool (false = nothing usable was captured).
// coach.history                             {}                                      sessions:[SessionRecord], bests, baseline|null
// coach.setBaseline                         {}  uses the last T1 result             baseline:{medianHz,sdSemitones,rangeSemitones}
// pads.add                                  {filePath, name?}  copies the file into app data, loads it in the background
//                                                                                   pad:Pad  (a failed load drops the pad + toast)
// pads.update                               {id, name?, gainDb?, destinations?, loop?, trimStartS?, trimEndS?, hotkey?, colour?}
//                                                                                   pad:Pad
// pads.remove                               {id}                                    pads:[Pad]
// pads.play                                 {id}  (a running looping pad toggles off)
// pads.stopAll                              {}
// replay.save                               {}  last 30 s of the broadcast        path:string (WAV 48 kHz 24-bit)
// openFolder                                {which:"data"|"replays"|"sounds"|"profiles"}
// test.record                               {seconds (1..15)}  records raw mic + processed broadcast side by side
// test.play                                 {which:"raw"|"processed"}  plays the take into the headphones
// test.stop / test.status                   {}                                      state:"idle"|"recording"|"playing", positionS, lengthS
// test.analyze                              {}                                      raw/processed:{noiseDb, voiceDb, snrDb, peakDb, envelope[]}, lengthS
// calib.apply also accepts params:ChainParams (scene tweaks applied on top of the calibration result).
// mixer.set                                 {mediaDevice?, chatDevice? (capture device names, "" = off), mediaDb?, chatDb?,
//                                            micDb? (-60..+6, your level in the broadcast), masterDb?, chatMix? (-1 media..+1 chat),
//                                            mediaMute?, chatMute?, masterMute?}   mixer:Mixer, mediaOpen, chatOpen
//   State gets "mixer" (same shape); meters get mediaPeakDb, chatPeakDb; latency gets mediaOpen, chatOpen.
// system.get                                {}                                      autostart, tray, globalHotkeys, supported:bool
// system.setAutostart / setTray / setGlobalHotkeys  {on:bool}                      autostart|tray|globalHotkeys (supported=false off-Windows)
// system.repairAudio                        {}  reopens devices, re-detects CABLE    messageCs, state:State
// about                                     {}                                      name, version, libraries:[{name,licence,url}]
//
// State (getState, setDevices, setLowLatency, and the "state" event):
//   { version, running:bool, vbcableDetected:bool,
//     devices:{ types:[string], currentType:string, inputs:[string], outputs:[string] },
//     selected:{ input, inputChannel, monitorOutput, broadcastOutput, broadcastResolved, lowLatency, bufferSamples },
//                ("" = default / auto; broadcastResolved = the device actually used, e.g. "CABLE Input (VB-Audio ...)")
//     settings:{ monitor:{enabled,volumeDb,source}, duckDb, ptt:{enabled,down}, mute:bool, bypass:bool, firstRun:bool,
//                hotkeys:{} },
//     profiles:[{id,name,kind,hasNoiseProfile}], currentId, profile:Profile, dirty:bool,
//     latency:{ monitorLatencyMs, broadcastLatencyMs, sampleRate, bufferSamples, inputLatencySamples, outputLatencySamples,
//               chainLatencySamples, secondaryOpen:bool, sameDevice:bool, broadcastDevice:string, deviceType:string,
//               denoiserActive:bool },
//     meters:{...same as the "meters" event...}, pads:[Pad] }
//
// EVENTS                                    payload
// ---------------------------------------------------------------------------------------------------------------------
// meters      (30 Hz)  { inputPeakDb, inputRmsDb, gateOpen:bool, gateGainDb, denoiseVad(0..1), deesserReductionDb,
//                        compGainReductionDb, limiterReductionDb, outputPeakDb, outputMomentaryLufs, outputShortTermLufs,
//                        monitorPeakDb, broadcastPeakDb, secondaryUnderruns, cpuPercent, monitorLatencyMs,
//                        broadcastLatencyMs, padsPlaying:[padId], muted:bool }     (dB values: -120 = silence)
// pitch       (30 Hz)  { hz (0 = unvoiced), midi (float, 0 if unvoiced), cents (-50..50 from the nearest note),
//                        clarity (0..1), noteCs ("A4", "H3", ...) }
// calib.level (30 Hz while a calibration step records) { step, seconds, peakDb, rmsDb }
// state       (after changes made natively: devices reopened, pad dropped, profile activated, ...)  State
// toast       { kind:"info"|"warn"|"error", textCs:string }   device failures, file load failures, retries
// =====================================================================================================================
#pragma once

#include <set>
#include <string>

#include <functional>
#include <map>

#include <juce_gui_extra/juce_gui_extra.h>

#include <hlas/calibration.h>

#include "AudioEngine.h"
#include "Storage.h"

class Bridge : private juce::Timer
{
public:
    struct Options
    {
        juce::File dataDir = Storage::defaultRoot();
        bool openDevices = true;  // false: offline engine (selftest)
    };
    using Done = std::function<void (const juce::var&)>;

    explicit Bridge (Options);
    bool hasUnsavedChanges() const noexcept { return dirty; }  // scene edits not saved yet
    ~Bridge() override;

    // Handles one call. `done` is invoked exactly once (maybe later, on the message thread).
    void call (const juce::String& method, const juce::var& args, Done done);
    std::function<void (const juce::String& event, const juce::var& payload)> emit;  // message thread

    AudioEngine& engine() { return eng; }
    const AppSettings& appSettings() const { return settings; }
    // Runs a hotkey/tray action: "mute", "ab", "nextProfile", "replay", "stopAll", "pad:<id>".
    void runAction (const juce::String& action);
    void setPttDown (bool down);
    // Called (message thread) when autostart/tray/global-hotkey settings or hotkey bindings change.
    std::function<void()> onSystemSettingsChanged;
    Storage& storage() { return store; }

private:
    using Handler = std::function<juce::var (const juce::var&)>;
    using AsyncHandler = std::function<void (const juce::var&, Done)>;

    void timerCallback() override;
    void registerMethods();
    juce::var stateVar();
    juce::var metersVar();
    juce::var profileVar (const StoredProfile&) const;
    juce::var padVar (const PadConfig&);
    juce::var padsVar();
    juce::var settingsVar() const;
    juce::var profilesListVar() const;
    void emitState();
    void flushPending();
    void toast (const juce::String& kind, const juce::String& textCs);
    void startEngine();
    void applyMutes();
    void activate (const StoredProfile&);
    void saveSettings() { store.saveSettings (settings); }
    void applyLanguage();
    juce::String updateUrl;  // set by update.check when a newer release exists  // sets hlas::gEnglish from settings.language ("" = system language)
    void persistPads() { store.savePads (eng.soundboard().pads()); }
    juce::var coachFinish (const juce::String& exercise, double targetMidi, const std::vector<hlas::PitchFrame>& track);
    void runBg (std::function<void()> work, std::function<void()> finish);

    Storage store;
    AudioEngine eng;
    AppSettings settings;
    StoredProfile current;
    juce::String savedParamsKey;  // JSON of the params last saved/loaded; dirty means the current ones differ
    bool dirty = false, mute = false, bypass = false, pttDown = false, openDevices = true;
    std::map<juce::String, Handler> sync;
    std::map<juce::String, AsyncHandler> async;
    int tick = 0;
    bool uiReady = false;
    std::vector<juce::var> pendingToasts;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
    std::set<std::string> mutedApps;  // apps whose own output is muted for "app capture"; unmuted on exit
    std::atomic<int> busy { 0 };
    std::unique_ptr<juce::FileChooser> chooser;

    hlas::Calibrator calibrator;
    bool calibActive = false;
    int calibStep = -1;
    hlas::ProfileKind calibKind = hlas::ProfileKind::Speaking;
    hlas::CalibrationResult calibResult;
    bool hasCalibResult = false;

    juce::String coachExercise;
    double coachTarget = 0.0;
    hlas::coach::SpeakingStats lastT1;
    std::vector<hlas::coach::SessionRecord> history;
    hlas::coach::PersonalBests bests;
    hlas::coach::SpeakingStats baseline;
};
