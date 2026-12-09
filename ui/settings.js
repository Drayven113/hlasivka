import { store, call, hlas, installCable } from './app.js';
import { ico } from './icons.js';
import { t, getLang, setLang } from './i18n.js';
import { h, fmt, fader, toggle, seg, select, toast } from './widgets.js';

const LIBS = [
  ['JUCE 9', 'AGPLv3', 'https://juce.com'], ['Hlasivka', 'AGPLv3', 'https://github.com/Drayven113/hlasivka'], ['RNNoise', 'BSD-3-Clause', 'https://github.com/xiph/rnnoise'],
  ['libebur128', 'MIT', 'https://github.com/jiixyj/libebur128'], ['Signalsmith Stretch', 'MIT', 'https://github.com/Signalsmith-Audio/signalsmith-stretch'],
  ['Urbanist', 'SIL Open Font License 1.1', 'https://fonts.google.com/specimen/Urbanist'], ['VB-CABLE (VB-Audio)', t('Donationware, samostatná instalace', 'Donationware, separate install'), 'https://vb-cable.com'], ['Lucide icons', 'ISC', 'https://lucide.dev'],
];
const HOTKEYS = [['mute', t('Ztlumit / zapnout mikrofon', 'Mute / unmute mic')], ['ab', t('Porovnání A/B', 'A/B compare')], ['nextProfile', t('Další scéna', 'Next scene')], ['replay', t('Uložit posledních 30 s', 'Save last 30 s')], ['stopAll', t('Zastavit všechny zvuky', 'Stop all sounds')], ['ptt', t('Push-to-talk (držet)', 'Push-to-talk (hold)')]];

export default {
  mount(el) {
    const devCard = h('div', { class: 'card' }), monCard = h('div', { class: 'card' }), cableCard = h('div', { class: 'card' }), sysCard = h('div', { class: 'card' });
    const keysCard = h('div', { class: 'card' }), aboutCard = h('div', { class: 'card' }), langCard = h('div', { class: 'card' });
    const pickLang = async (v) => { await call('setSettings', { language: v }); setLang(v); };
    const upd = h('p', { class: 'note' }, '');
    langCard.append(h('h2', {}, t('Jazyk a aktualizace', 'Language and updates')),
      h('div', { class: 'field' }, h('span', {}, t('Jazyk aplikace', 'App language')), seg([['en', 'English'], ['cs', 'Čeština']], getLang(), pickLang, t('Jazyk', 'Language'))),
      h('div', { class: 'row' }, h('button', { class: 'btn', onclick: async () => {
        upd.textContent = t('Kontroluju…', 'Checking…');
        const r = await hlas.call('update.check');
        if (!r || !r.ok) { upd.textContent = t('Nepodařilo se zjistit (jsi online?).', 'Could not check (are you online?).'); return; }
        if (!r.available) { upd.textContent = t('Máš nejnovější verzi ', 'You have the latest version ') + store.state.version + '.'; return; }
        upd.replaceChildren(t('K dispozici je verze ', 'Version ') + r.version + t('. ', ' is available. '), h('button', { class: 'btn small primary', onclick: () => call('update.install') }, t('Aktualizovat', 'Update')));
      } }, ico('refresh-cw', 18), t('Zkontrolovat aktualizace', 'Check for updates'))), upd);

    function renderDevices() {
      const s = store.state, d = s.devices, sel = s.selected;
      const opts = (list, auto) => [['', auto], ...list.map((n) => [n, n])];
      const lat = s.latency || {};
      devCard.replaceChildren(h('h2', {}, t('Zařízení', 'Devices')),
        h('label', { class: 'field' }, t('Mikrofon', 'Microphone'), select(opts(d.inputs, t('Výchozí mikrofon Windows', 'Windows default mic')), sel.input, (v) => apply({ input: v }), t('Mikrofon', 'Microphone'))),
        h('label', { class: 'field' }, t('Kanál mikrofonu', 'Mic channel'), select([['-1', t('Oba kanály (průměr)', 'Both channels (average)')], ['0', t('Levý / kanál 1', 'Left / channel 1')], ['1', t('Pravý / kanál 2', 'Right / channel 2')]], String(sel.inputChannel), (v) => apply({ inputChannel: +v }), t('Kanál', 'Channel'))),
        h('label', { class: 'field' }, t('Sluchátka (odposlech)', 'Headphones (monitor)'), select(opts(d.speakers || d.outputs, t('Výchozí výstup Windows', 'Windows default output')), sel.monitorOutput, (v) => apply({ monitorOutput: v }), t('Sluchátka', 'Headphones'))),
        h('label', { class: 'field' }, t('Virtuální mikrofon (vysílání)', 'Virtual mic (broadcast)'), select(opts(d.outputs, t('Automaticky: CABLE Input', 'Automatic: Hlasivka Mic')), sel.broadcastOutput, (v) => apply({ broadcastOutput: v }), t('Vysílání', 'Broadcast'))),
        h('p', { class: 'note' }, t('Používá se: ', 'In use: ') + (sel.broadcastResolved || t('nic', 'nothing')) + ' · ' + (lat.deviceType || '') + ' · ' + (lat.sampleRate ? fmt.num(lat.sampleRate / 1000, 0) + ' kHz' : '') + (lat.bufferSamples ? ' · buffer ' + lat.bufferSamples : '') + (lat.denoiserActive === false ? t(' · AI odšumění neběží (potřebuje 48 kHz)', ' · AI noise removal is off (needs 48 kHz)') : '')),
        h('label', { class: 'opt' }, toggle({ label: t('Nízké zpoždění', 'Low delay'), checked: sel.lowLatency, onChange: async (v) => { const r = await call('setLowLatency', { on: v }); if (r.ok) store.setState(r.state); } }),
          h('span', {}, h('b', {}, t('Nízké zpoždění odposlechu', 'Low monitor delay')), h('br'), h('span', { class: 'note' }, t('Menší zpoždění, když se posloucháš, a nic se nezamyká: mikrofon i sluchátka dál fungují v ostatních aplikacích. Když to zařízení neumí, Hlasivka sama přepne na běžný režim. Bezdrátová sluchátka mají vlastní zpoždění, to se změnit nedá.', 'A shorter delay when you hear yourself, and nothing gets locked: other apps keep using the mic and headphones. If the device can\'t do it, Hlasivka switches to the normal mode on its own. Wireless headsets add their own delay, which can\'t be changed.')))),
        h('button', { class: 'btn', style: 'justify-self:start', onclick: async () => { const r = await call('system.repairAudio'); if (r.ok) { toast('info', r.messageCs || t('Zařízení znovu otevřena.', 'Devices reopened.')); store.refresh(); } } }, t('Opravit zvuk', 'Fix audio')),
        h('p', { class: 'note' }, t('Najde tvůj skutečný mikrofon a sluchátka (ne virtuální kabely), přepne do sdíleného režimu a znovu připojí Hlasivka Mic.', 'Finds your real mic and headphones (not virtual cables), switches to shared mode and reconnects Hlasivka Mic.')));
    }
    async function apply(a) { const r = await call('setDevices', a); if (r.ok) store.setState(r.state); }

    function renderMonitor() {
      const m = store.state.settings.monitor;
      monCard.replaceChildren(h('h2', {}, t('Odposlech', 'Monitor')),
        h('label', { class: 'opt' }, toggle({ label: t('Odposlech zapnut', 'Monitor on'), checked: m.enabled, onChange: (v) => setMon({ enabled: v }) }), h('span', {}, t('Slyšet se ve sluchátkách', 'Hear yourself in the headphones'))),
        h('p', { class: 'note' }, t('Jen se sluchátky. S reproduktory by vznikla zpětná vazba (pískání).', 'Headphones only. Speakers would cause feedback (howling).')),
        fader({ label: t('Hlasitost odposlechu', 'Monitor volume'), min: -60, max: 0, step: 0.5, value: m.volumeDb, def: -6, format: fmt.db, onInput: (v) => setMon({ volumeDb: v }) }),
        h('div', { class: 'field' }, h('span', { class: 'muted', style: 'font-size:13px' }, t('Co slyšíš', 'What you hear')), seg([['auto', t('Auto', 'Auto')], ['direct', t('Rychlý', 'Fast')], ['broadcast', t('Plný zvuk', 'Full sound')]], m.source, (v) => setMon({ source: v }), t('Zdroj odposlechu', 'Monitor source'))),
        h('p', { class: 'note' }, t('Auto: bez efektů slyšíš rychlou verzi s menším zpožděním, jakmile zapneš dozvuk, autotune, harmonizér nebo změnu hlasu, přepne se na plný zvuk, jak tě slyší ostatní (zpoždění je o něco větší). Rychlý: nikdy bez efektů. Plný zvuk: vždy celý řetězec.', 'Auto: without effects you hear the fast version with less delay, as soon as you turn on reverb, autotune, harmonizer or a voice change it switches to the full sound, as others hear you (a bit more delay). Fast: never with effects. Full sound: always the whole chain.')));
    }
    async function setMon(a) { const r = await call('setMonitor', a); if (r.ok) store.state.settings.monitor = r.monitor; }

    function renderCable() {
      const ok = store.state.vbcableDetected;
      cableCard.replaceChildren(h('h2', {}, t('Virtuální mikrofon', 'Virtual mic')),
        ok ? h('div', { class: 'report good' }, t('Virtuální mikrofon běží. Hlasivka do něj posílá upravený hlas.', 'The virtual mic is running. Hlasivka sends your processed voice into it.'))
          : h('div', { class: 'report bad' }, t('Virtuální mikrofon chybí. Bez něj ostatní aplikace upravený hlas neuslyší.', 'The virtual mic is missing. Without it other apps can\'t hear your processed voice.')),
        h('div', { class: 'row' },
          h('button', { class: 'btn ' + (ok ? '' : 'primary'), onclick: () => installCable(false) }, ico('download', 18), ok ? t('Opravit virtuální mikrofon', 'Repair the virtual mic') : t('Nastavit automaticky', 'Set up automatically')),
          h('button', { class: 'btn ghost', onclick: () => installCable(true) }, t('Nainstalovat A+B pro Mixer', 'Install A+B for the Mixer'))),
        h('p', { class: 'note' }, t('Hlasivka stáhne oficiální VB-CABLE, nainstaluje ho a ve Windows ho uvidíš jako „Hlasivka Mic“. „Přidat kanály pro Mixer“ přidá i „Hlasivka Media“ a „Hlasivka Chat“. Windows se zeptá na oprávnění a ovladač, obojí potvrď.',
          'Hlasivka downloads the official VB-CABLE, installs it and Windows shows it as "Hlasivka Mic". "Add Mixer channels" also adds "Hlasivka Media" and "Hlasivka Chat". Windows asks for permission and about the driver; confirm both.')),
        h('p', { class: 'note' }, t('VB-CABLE je donationware od VB-Audio (vb-cable.com). Když ti slouží, podpoř autora dobrovolným příspěvkem. Hlasivka ho nenese s sebou, stahuje ho přímo od VB-Audio.', 'VB-CABLE is donationware by VB-Audio (vb-cable.com). If it works for you, support the author with a voluntary donation. Hlasivka doesn\'t ship it, it downloads it directly from VB-Audio.')),
        h('h3', {}, t('Discord', 'Discord')),
        h('ol', { class: 'guide' }, h('li', {}, t('Discord → Nastavení → ', 'Discord → Settings → '), h('b', {}, t('Hlas a video', 'Voice & Video')), '.'), h('li', {}, t('Vstupní zařízení: ', 'Input device: '), h('b', {}, 'Hlasivka Mic'), '.'),
          h('li', {}, t('Vypni v Discordu ', 'Turn off Discord\'s '), h('b', {}, t('potlačení šumu, echo cancellation a automatické zesílení', 'noise suppression, echo cancellation and automatic gain')), t(', Hlasivka to dělá líp.', ', Hlasivka does it better.')),
          h('li', {}, t('Citlivost vstupu nastav ručně nízko, třeba −60 dB (gate řeší Hlasivka).', 'Set input sensitivity manually low, e.g. −60 dB (Hlasivka handles the gate).'))),
        h('p', { class: 'note' }, t('OBS: Zdroj zvukového vstupu → Hlasivka Mic. Hlasivka musí běžet, jinak bude virtuální mikrofon potichu.', 'OBS: Audio input capture → Hlasivka Mic. Hlasivka has to be running or the virtual mic stays silent.')),
        h('p', { class: 'note' }, t('Zoom: Nastavení → Zvuk → Pokročilé → zapni Původní zvuk (Original Sound) a mikrofon nastav na Hlasivka Mic. Teams: v zařízeních vyber Hlasivka Mic a potlačení šumu dej na Nízké nebo Vypnuto.', 'Zoom: Settings → Audio → Advanced → turn on Original Sound and pick Hlasivka Mic. Teams: pick Hlasivka Mic in the device settings and set noise suppression to Low or Off.')));
    }

    async function renderSystem() {
      const r = await hlas.call('system.get');
      const sup = r && r.ok !== false && r.error !== 'unknown_method';
      const st = sup ? r : { autostart: false, tray: true, globalHotkeys: false, startupSound: true };
      const row = (label, sub, key, method) => h('label', { class: 'opt' },
        toggle({ label, checked: st[key], onChange: async (v) => { const x = await call(method, { on: v }); if (!x.ok) renderSystem(); } }), h('span', {}, h('b', {}, label), h('br'), h('span', { class: 'note' }, sub)));
      sysCard.replaceChildren(h('h2', {}, t('Systém', 'System')),
        sup ? h('div', { class: 'stack' },
          row(t('Spouštět s Windows', 'Start with Windows'), t('Hlasivka naběhne po přihlášení skrytá v oznamovací oblasti.', 'Hlasivka starts hidden in the tray after you sign in.'), 'autostart', 'system.setAutostart'),
          row(t('Zavřením schovat do lišty', 'Close to tray'), t('Křížek aplikaci neukončí, takže virtuální mikrofon dál funguje.', 'The X button doesn\'t quit, so the virtual mic keeps working.'), 'tray', 'system.setTray'),
          row(t('Zvuk při spuštění', 'Startup sound'), t('Krátké whoosh, když se Hlasivka načítá. Při startu s Windows se nepřehrává.', 'A short whoosh while Hlasivka loads. It doesn\'t play when started with Windows.'), 'startupSound', 'system.setStartupSound'),
          row(t('Globální zkratky', 'Global shortcuts'), t('Zkratky fungují i ve hrách a jiných aplikacích.', 'Shortcuts work in games and other apps too.'), 'globalHotkeys', 'system.setGlobalHotkeys'))
          : h('p', { class: 'muted' }, t('Systémová integrace je dostupná jen ve Windows verzi.', 'System integration is only in the Windows version.')),
        h('h3', {}, t('Data', 'Data')),
        h('div', { class: 'row' }, ...[['data', t('Složka dat', 'Data folder')], ['profiles', t('Profily', 'Scenes')], ['sounds', t('Zvuky', 'Sounds')], ['replays', t('Záznamy', 'Recordings')]].map(([w, t]) => h('button', { class: 'btn small', onclick: () => call('openFolder', { which: w }) }, t))));
    }

    function renderKeys() {
      const hk = store.state.settings.hotkeys || {};
      keysCard.replaceChildren(h('h2', {}, t('Klávesové zkratky', 'Shortcuts')), h('p', { class: 'note' }, t('Klikni do pole a stiskni kombinaci. Backspace zkratku smaže. Zkratky zvuků nastavíš v Soundboardu.', 'Click a field and press a combination. Backspace clears it. Sound shortcuts live in the Soundboard.')),
        ...HOTKEYS.map(([k, label]) => {
          const inp = h('input', { class: 'input', readonly: true, value: hk[k] || '', placeholder: t('nenastaveno', 'not set'), 'aria-label': label, style: 'width:180px' });
          inp.addEventListener('keydown', async (e) => {
            e.preventDefault();
            if (['Control', 'Shift', 'Alt', 'Meta', 'Tab'].includes(e.key)) return;
            inp.value = e.key === 'Backspace' || e.key === 'Delete' ? '' : [e.ctrlKey && 'Ctrl', e.altKey && 'Alt', e.shiftKey && 'Shift', e.key.length === 1 ? e.key.toUpperCase() : e.key].filter(Boolean).join('+');
            const r = await call('setSettings', { hotkeys: { ...store.state.settings.hotkeys, [k]: inp.value } });
            if (r.ok) store.state.settings = { ...store.state.settings, ...r.settings };
          });
          return h('div', { class: 'row between' }, h('span', {}, label), inp);
        }));
    }

    aboutCard.append(h('h2', {}, t('O aplikaci', 'About')), h('p', { class: 'muted' }, 'Hlasivka ' + store.state.version + t('. Osobní projekt Filipa Odvody. Všechno zpracování běží lokálně: žádný cloud, žádný účet.', '. A personal project by Filip Odvody. All processing runs locally: no cloud, no account.')),
      h('ul', { class: 'guide', style: 'list-style:none;padding:0' }, ...LIBS.map(([n, l, u]) => h('li', {}, h('a', { href: u, target: '_blank', rel: 'noopener', style: 'color:var(--lav)' }, n), ', ', l))));

    el.append(h('div', { class: 'head' }, h('div', {}, h('h1', {}, t('Nastavení', 'Settings')), h('p', {}, t('Zařízení, odposlech, virtuální mikrofon a systémová integrace.', 'Devices, monitor, virtual mic and system integration.')))),
      h('div', { class: 'set' }, cableCard, devCard, monCard, langCard, sysCard, keysCard, aboutCard));
    store.on((w) => { if (w === 'state') { renderDevices(); renderMonitor(); renderCable(); renderKeys(); } });
    renderDevices(); renderMonitor(); renderCable(); renderKeys(); renderSystem();
  },
};
