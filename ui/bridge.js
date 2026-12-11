// Bridge between the UI and the C++ engine (contract: app/src/Bridge.h).
// Inside the app it speaks JUCE's frontend protocol; in a plain browser a full mock makes every screen usable.
const hasJuce = typeof window !== 'undefined' && window.__JUCE__ !== undefined;

async function makeNative() {
  const { getNativeFunction } = await import('./juce/index.js');
  const fn = getNativeFunction('hlas');
  return {
    call: async (method, args = {}) => {
      const r = await fn(method, args);
      return typeof r === 'string' ? JSON.parse(r) : r;
    },
    on: (event, cb) => window.__JUCE__.backend.addEventListener(event, cb),
    mock: false,
  };
}

// ---------------------------------------------------------------- mock ------------------------------------------------
function defaultParams() {
  return {
    input: { gainDb: 4 },
    gate: { on: true, thresholdDb: -52, rangeDb: 25, attackMs: 2, holdMs: 80, releaseMs: 150 },
    denoise: { on: true, amount: 0.75, spectralReductionDb: 12 },
    leveler: { on: true, targetDb: -23, maxGainDb: 12 },
    deplosive: { on: true, thresholdDb: -30 },
    eq: { on: true, hpfHz: 90, lowShelf: { freq: 150, gainDb: 0 },
      bands: [{ on: true, freq: 220, gainDb: -2.5, q: 1.2 }, { on: true, freq: 500, gainDb: -1, q: 1 }, { on: false, freq: 1000, gainDb: 0, q: 1 },
        { on: true, freq: 3000, gainDb: 2, q: 0.9 }, { on: false, freq: 5000, gainDb: 0, q: 1 }, { on: false, freq: 8000, gainDb: 0, q: 1 }],
      highShelf: { freq: 10000, gainDb: 2 } },
    deesser: { on: true, freqHz: 5600, thresholdDb: -32, maxReductionDb: 8 },
    comp: { on: true, thresholdDb: -24, ratio: 3, kneeDb: 6, attackMs: 10, releaseMs: 120, makeupDb: 6 },
    saturation: { on: false, driveDb: 4, mix: 0.3 },
    effects: { pitch: { on: false, semitones: 0, formantSemitones: 0, preserveFormant: true },
      autotune: { on: false, key: 0, scale: 1, retuneMs: 40, amount: 1, humanize: 0.2 },
      harmonizer: { on: false, voices: [{ on: true, interval: 2, gainDb: -6 }, { on: false, interval: -3, gainDb: -8 }] },
      reverb: { on: false, type: 2, sizeS: 1.4, damping: 0.5, preDelayMs: 20, mix: 0.15 },
      voiceFx: { type: 0, amount: 1 } },
    limiter: { on: true, ceilingDb: -1, releaseMs: 60 },
    output: { gainDb: 0, targetLufs: -16 },
    macro: { shape: 0.7, intensity: 0.5 },
  };
}

function makeMock() {
  const L = new Map();
  const emit = (e, p) => (L.get(e) || []).forEach((cb) => cb(p));
  const clone = (o) => JSON.parse(JSON.stringify(o));
  const profiles = [
    { id: 'zpev', name: 'Zpěv', kind: 'singing', hasNoiseProfile: false },
    { id: 'mluveni', name: 'Mluvení', kind: 'speaking', hasNoiseProfile: true },
    { id: 'stream', name: 'Stream', kind: 'stream', hasNoiseProfile: false },
  ];
  const paramsById = { zpev: defaultParams(), mluveni: defaultParams(), stream: defaultParams() };
  paramsById.zpev.effects.reverb.on = true;
  let currentId = 'mluveni';
  const savedKey = Object.fromEntries(Object.entries(paramsById).map(([k, v]) => [k, JSON.stringify(v)]));
  let dirty = false;
  const pads = [
    { id: 'p1', name: 'Airhorn', file: 'airhorn.wav', gainDb: -6, destinations: { broadcast: true, monitor: true }, loop: false, trimStartS: 0, trimEndS: 0, hotkey: 'F5', colour: 9, playing: false },
    { id: 'p2', name: 'Potlesk', file: 'applause.mp3', gainDb: -8, destinations: { broadcast: true, monitor: true }, loop: false, trimStartS: 0, trimEndS: 0, hotkey: 'F6', colour: 3, playing: false },
    { id: 'p3', name: 'Ba dum tss', file: 'rimshot.wav', gainDb: -4, destinations: { broadcast: true, monitor: false }, loop: false, trimStartS: 0, trimEndS: 0, hotkey: '', colour: 12, playing: false },
  ];
  const lang = (() => { try { return localStorage.getItem('hlas.lang') || ((navigator.language || 'en').startsWith('cs') ? 'cs' : 'en'); } catch { return 'en'; } })();
  const settings = { lang, language: lang, monitor: { enabled: false, volumeDb: -6, source: 'auto' }, duckDb: -8, ptt: { enabled: false, down: false }, mute: false, bypass: false, firstRun: false, hotkeys: { mute: 'Ctrl+Shift+M' } };
  const selected = { input: 'Mikrofon (USB Audio Device)', inputChannel: -1, monitorOutput: 'Sluchátka (Realtek Audio)', broadcastOutput: '', broadcastResolved: 'Hlasivka Mic (VB-Audio Virtual Cable)', lowLatency: true, bufferSamples: 0 };
  const profileObj = (id) => ({ ...profiles.find((p) => p.id === id), createdIso: '2026-12-07T18:00:00Z', micNote: '', params: clone(paramsById[id]) });
  const latency = () => ({ monitorLatencyMs: selected.lowLatency ? 7.8 : 16.4, broadcastLatencyMs: 31.2, sampleRate: 48000, bufferSamples: 128, inputLatencySamples: 96, outputLatencySamples: 96, chainLatencySamples: 1103, secondaryOpen: true, sameDevice: false, broadcastDevice: selected.broadcastResolved, deviceType: selected.lowLatency ? 'Windows Audio (Low Latency Mode)' : 'Windows Audio', denoiserActive: true, mediaOpen: !!mixer.mediaDevice, chatOpen: !!mixer.chatDevice });
  const neutralEq = () => ({ on: true, hpfHz: 0, lowShelf: { freq: 120, gainDb: 0 }, highShelf: { freq: 8000, gainDb: 0 }, bands: [180, 400, 800, 1600, 3200, 6400].map((f) => ({ on: true, freq: f, gainDb: 0, q: 1 })) });
  const mixer = { mediaSrc: ['app:chrome.exe'], chatSrc: ['app:Discord.exe'], mutedApps: ['chrome.exe', 'Discord.exe'], mediaEq: neutralEq(), chatEq: neutralEq(), masterEq: neutralEq(), shareMedia: false, shareDb: -12, duck: false, duckDb: -12, mediaDb: -6, chatDb: 0, micDb: 0, masterDb: -3, chatMix: 0, mediaMute: false, chatMute: false, masterMute: false, presetsJson: '[]' };
  let meters = {};
  let cable = /cable=0/.test(location.search) ? false : true;
  const state = () => ({ version: '0.5.0', running: true, vbcableDetected: cable, cableAutoInstall: true,
    devices: { types: ['Windows Audio', 'Windows Audio (Exclusive Mode)'], currentType: latency().deviceType, inputs: ['Mikrofon (USB Audio Device)', 'Mikrofon (Realtek Audio)', 'CABLE-A Output (VB-Audio Cable A)', 'CABLE-B Output (VB-Audio Cable B)'], speakers: ['Sluchátka (Realtek Audio)', 'Reproduktory (SteelSeries Arctis 1 Wireless)'], outputs: ['Sluchátka (Realtek Audio)', 'Reproduktory (SteelSeries Arctis 1 Wireless)', 'Hlasivka Mic Feed - do not use (VB-Audio Virtual Cable)', 'Hlasivka Chat (VB-Audio Cable A)', 'Hlasivka Media (VB-Audio Cable B)'] },
    selected: clone(selected), settings: clone(settings), profiles: clone(profiles), currentId, profile: profileObj(currentId), dirty, latency: latency(), meters, pads: clone(pads), mixer: clone(mixer) });

  // live meters + pitch, a slowly "talking" fake voice
  let t = 0;
  setInterval(() => {
    t += 1 / 30;
    const talk = Math.max(0, Math.sin(t * 2.1) * 0.6 + Math.sin(t * 5.3) * 0.4);
    const inPk = -60 + talk * 50 + Math.random() * 3;
    const voiced = talk > 0.25;
    meters = { levelerGainDb: voiced ? 3.5 + Math.sin(t) * 2 : 3.5, inputPeakDb: inPk, inputRmsDb: inPk - 9, gateOpen: voiced, gateGainDb: voiced ? 0 : -25, denoiseVad: voiced ? 0.9 : 0.05,
      deesserReductionDb: voiced && Math.random() > 0.8 ? 3 + Math.random() * 3 : 0, compGainReductionDb: voiced ? talk * 7 : 0, limiterReductionDb: talk > 0.95 ? 1.2 : 0,
      outputPeakDb: settings.mute ? -120 : inPk + 8, outputMomentaryLufs: voiced ? -16 - Math.random() * 2 : -40, outputShortTermLufs: -16.4,
      monitorPeakDb: settings.monitor.enabled ? inPk : -120, mediaPeakDb: mixer.mediaSrc.length && !mixer.mediaMute ? -18 + Math.sin(t * 3.1) * 6 + Math.random() * 3 + mixer.mediaDb : -120, chatPeakDb: mixer.chatSrc.length && !mixer.chatMute && Math.sin(t * 0.9) > 0 ? -16 + Math.random() * 8 + mixer.chatDb : -120, broadcastPeakDb: settings.mute ? -120 : inPk + 8, secondaryUnderruns: 0, cpuPercent: 6 + Math.random(),
      monitorLatencyMs: latency().monitorLatencyMs, broadcastLatencyMs: 31.2, padsPlaying: pads.filter((p) => p.playing).map((p) => p.id), muted: settings.mute };
    emit('meters', meters);
    const midi = voiced ? 57 + Math.sin(t * 0.7) * 3 + Math.sin(t * 34) * 0.12 : 0;
    const hz = midi ? 440 * 2 ** ((midi - 69) / 12) : 0;
    const names = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'H'];
    const r = Math.round(midi);
    emit('pitch', { hz, midi, cents: midi ? (midi - r) * 100 : 0, clarity: voiced ? 0.95 : 0.2, noteCs: midi ? names[(r % 12 + 12) % 12] + (Math.floor(r / 12) - 1) : '' });
    if (calib.recording) emit('calib.level', { step: calib.step, seconds: (performance.now() - calib.t0) / 1000, peakDb: inPk, rmsDb: inPk - 9 });
  }, 1000 / 30);

  const calib = { recording: false, step: '', t0: 0, kind: 'speaking' };
  const test = { state: 'idle', t0: 0, len: 8 };
  let coach = null;
  let bests = { bestPitchScore: 78, bestSustainSd: 14.2, bestMptS: 17.4, lowMidi: 43, highMidi: 67, weekSessions: 2 };
  const sessions = [{ exercise: 'S3', iso: '2026-12-05T18:00:00Z', score: 71 }, { exercise: 'S3', iso: '2026-12-06T18:00:00Z', score: 78 }, { exercise: 'S7', iso: '2026-12-06T18:10:00Z', mptS: 17.4 }];
  const ok = (o = {}) => ({ ok: true, ...o });
  const H = {
    ping: () => ok({ version: 'mock' }),
    getState: () => ok(state()),
    setDevices: (a) => { Object.assign(selected, a); return ok({ state: state() }); },
    setLowLatency: (a) => { selected.lowLatency = !!a.on; return ok({ state: state() }); },
    setMonitor: (a) => { Object.assign(settings.monitor, a); return ok({ monitor: settings.monitor }); },
    setParams: (a) => { paramsById[currentId] = clone(a.params); dirty = JSON.stringify(a.params) !== savedKey[currentId]; return ok({ params: a.params, dirty }); },
    setBypass: (a) => { settings.bypass = !!a.on; return ok({ bypass: settings.bypass }); },
    setMute: (a) => { settings.mute = !!a.on; return ok({ mute: settings.mute }); },
    setPtt: (a) => { Object.assign(settings.ptt, a); return ok({ ptt: settings.ptt }); },
    setSettings: (a) => { Object.assign(settings, a); if (a.language) settings.lang = a.language; return ok({ settings }); },
    'profiles.list': () => ok({ profiles, currentId }),
    'profiles.load': (a) => { currentId = a.id; paramsById[a.id] = JSON.parse(savedKey[a.id]); dirty = false; return ok({ profile: profileObj(a.id) }); },
    'profiles.save': () => { savedKey[currentId] = JSON.stringify(paramsById[currentId]); dirty = false; return ok({ profile: profileObj(currentId) }); },
    'profiles.saveAs': (a) => { const id = 'p' + Date.now(); profiles.push({ id, name: a.name, kind: a.kind || 'speaking', hasNoiseProfile: false }); paramsById[id] = clone(paramsById[currentId]); savedKey[id] = JSON.stringify(paramsById[id]); dirty = false; currentId = id; return ok({ profile: profileObj(id) }); },
    'profiles.delete': (a) => { const i = profiles.findIndex((p) => p.id === a.id); if (i >= 0 && profiles.length > 1) profiles.splice(i, 1); if (currentId === a.id) currentId = profiles[0].id; return ok({ profiles, currentId }); },
    'profiles.rename': (a) => { const p = profiles.find((x) => x.id === a.id); if (p) p.name = a.name; return ok({ profile: profileObj(a.id) }); },
    'profiles.exportPath': (a) => ok({ path: 'C:\\Users\\Filip\\AppData\\Roaming\\Hlasivka\\profiles\\' + a.id + '.json' }),
    'profiles.import': () => ok({ profile: profileObj(currentId) }),
    pickFile: () => ok({ path: 'C:\\Users\\Filip\\Music\\zvuk.wav' }),
    'pads.pickFile': () => ok({ path: 'C:\\Users\\Filip\\Music\\zvuk.wav' }),
    'calib.begin': (a) => { calib.kind = a.kind; return ok({ steps: a.kind === 'singing' ? ['level', 'silence', 'reading', 'sibilance', 'plosives', 'range'] : ['level', 'silence', 'reading', 'sibilance', 'plosives'] }); },
    'calib.startStep': (a) => { calib.recording = true; calib.step = a.step; calib.t0 = performance.now(); return ok({ step: a.step }); },
    'calib.stopStep': () => { calib.recording = false; const bad = calib.step === 'reading' && (performance.now() - calib.t0) < 4000;
      return ok({ step: calib.step, report: bad ? { ok: false, messageCs: 'Nahrál jsem málo řeči. Přečti prosím celý text ještě jednou.', metrics: {} } : { ok: true, messageCs: 'V pořádku.', metrics: {} } }); },
    'calib.compute': async () => { await new Promise((r) => setTimeout(r, 900)); return ok({ params: defaultParams(), hasNoiseProfile: true, metrics: { noiseFloorDb: -58.2, snrDb: 38.5, sibilanceHz: 5600 },
      explanation: ['Šum v místnosti −58 dB, hlavně ventilátor. Gate je na −50 dB a odšumění na 55 %.', 'Řeč máš ve špičkách na −12 dBFS, vstupní zesílení +4 dB.', 'Kolem 220 Hz máš navíc 3 dB, ubral jsem je. Ve 3 kHz jsem přidal 2 dB pro srozumitelnost.', 'Sykavky máš kolem 5,6 kHz, tam pracuje de-esser.', 'Výsledná hlasitost −16 LUFS, špička −1 dB.'] }); },
    'calib.apply': (a) => H['profiles.saveAs']({ name: a.name, kind: calib.kind }),
    'calib.cancel': () => { calib.recording = false; return ok(); },
    'coach.start': (a) => { coach = a; return ok(); },
    'coach.stop': async () => { await new Promise((r) => setTimeout(r, 400)); const e = coach?.exercise || 'S3';
      const res = { S1: { pass: true, voicedS: 64, longestBreakS: 0.2 }, S2: { lowMidi: 43, highMidi: 69, lowHz: 98, highHz: 440, lowNote: 'G2', highNote: 'A4', cracks: 1 },
        S3: { meanCents: 12.4, sdCents: 9.1, score: 75, tier: 'good' }, S6: { durationS: 6.2, sdCents: 11.8, driftCentsPerS: -1.4, vibratoRateHz: 5.4, vibratoExtentCents: 48, hasVibrato: true },
        S7: { mptS: 18.2 }, T1: { medianHz: 118, sdSemitones: 2.3, rangeSemitones: 8.4 }, T5: { sdRatio: 1.25, rangeRatio: 1.18 } }[e];
      sessions.push({ exercise: e, iso: new Date().toISOString(), score: res.score }); return ok({ result: { exercise: e, ok: true, score: res.score ?? 80, ...res }, newBests: e === 'S7' ? ['mpt'] : [], bests }); },
    'coach.history': () => ok({ sessions, bests, baseline: { medianHz: 116, sdSemitones: 1.9, rangeSemitones: 7.2 } }),
    'coach.setBaseline': () => ok({ baseline: { medianHz: 118, sdSemitones: 2.3, rangeSemitones: 8.4 } }),
    'pads.add': (a) => { const p = { id: 'p' + Date.now(), name: a.name || 'Nový zvuk', file: a.filePath, gainDb: -6, destinations: { broadcast: true, monitor: true }, loop: false, trimStartS: 0, trimEndS: 0, hotkey: '', colour: pads.length % 16, playing: false }; pads.push(p); return ok({ pad: p }); },
    'pads.update': (a) => { const p = pads.find((x) => x.id === a.id); Object.assign(p, a); return ok({ pad: p }); },
    'pads.remove': (a) => { const i = pads.findIndex((x) => x.id === a.id); if (i >= 0) pads.splice(i, 1); return ok({ pads }); },
    'pads.play': (a) => { const p = pads.find((x) => x.id === a.id); p.playing = true; setTimeout(() => { p.playing = false; }, 1500); return ok(); },
    'pads.stopAll': () => { pads.forEach((p) => { p.playing = false; }); return ok(); },
    'replay.save': () => ok({ path: 'C:\\Users\\Filip\\AppData\\Roaming\\Hlasivka\\replays\\Hlasivka-2026-12-07-203000.wav' }),
    openFolder: () => ok(), openLink: () => ok(),
    'test.record': (a) => { test.state = 'recording'; test.t0 = performance.now(); test.len = a.seconds || 8; setTimeout(() => { if (test.state === 'recording') test.state = 'idle'; }, test.len * 1000); return ok(); },
    'test.play': () => { test.state = 'playing'; setTimeout(() => { test.state = 'idle'; }, 2500); return ok(); },
    'test.stop': () => { test.state = 'idle'; return ok(); },
    'test.status': () => ok({ state: test.state, positionS: (performance.now() - test.t0) / 1000, lengthS: test.len }),
    'test.analyze': () => { const env = (noise, gain) => Array.from({ length: 240 }, (_, i) => { const v = Math.max(0, Math.sin(i / 9) * Math.sin(i / 37)); return v > 0.15 ? v * gain : noise * (0.6 + Math.random() * 0.8); });
      return ok({ lengthS: 8, raw: { noiseDb: -47.5, voiceDb: -21.2, snrDb: 26.3, peakDb: -6.4, envelope: env(0.02, 0.35) }, processed: { noiseDb: -71.8, voiceDb: -14.1, snrDb: 57.7, peakDb: -1.0, envelope: env(0.0008, 0.8) } }); },
    'mixer.apps': () => ok({ supported: true, apps: [{ exe: 'Spotify.exe', active: true }, { exe: 'chrome.exe', active: true }, { exe: 'Discord.exe', active: false }] }),
    'mixer.set': (a) => { Object.assign(mixer, a); return ok({ mixer: clone(mixer), mediaOpen: mixer.mediaSrc.length > 0, chatOpen: mixer.chatSrc.length > 0 }); },
    'system.get': () => ok({ autostart: false, tray: true, globalHotkeys: true, startupSound: true, supported: true }),
    'system.setStartupSound': (a) => ok({ startupSound: !!a.on }),
    'system.setAutostart': (a) => ok({ autostart: !!a.on }),
    'system.setTray': (a) => ok({ tray: !!a.on }),
    'system.setGlobalHotkeys': (a) => ok({ globalHotkeys: !!a.on }),
    'system.repairAudio': () => ok({ messageCs: 'Zařízení znovu otevřena, VB-CABLE nalezen.', state: state() }),
    about: () => ok({ name: 'Hlasivka', version: '0.5.0', libraries: [] }),
    'system.installCable': async () => { await new Promise((r) => setTimeout(r, 1200)); cable = true; return ok({ messageCs: 'Hotovo! Virtuální mikrofon „Hlasivka Mic“ je připravený.', state: state() }); },
    'update.check': () => ok({ available: /update=1/.test(location.search), version: '0.5.0', url: '', notes: '' }),
    'update.install': () => ok(),
    'window.minimize': () => ok(), 'window.toggleMaximize': () => ok(), 'window.close': () => ok(), 'window.drag': () => ok(), 'window.mini': () => ok(), 'window.ready': () => ok(), 'window.quitNow': () => ok(),
  };
  return {
    call: async (method, args = {}) => (H[method] ? H[method](args) : { ok: false, error: 'unknown_method' }),
    on: (event, cb) => { if (!L.has(event)) L.set(event, []); L.get(event).push(cb); },
    mockEmit: emit, mock: true,
  };
}

window.hlas = hasJuce ? await makeNative() : makeMock();
export default window.hlas;
