import { store, call, hlas } from './app.js';
import { h, fmt, fader, toggle, seg, select, toast } from './widgets.js';

const LIBS = [
  ['JUCE 9', 'Starter licence', 'https://juce.com'], ['RNNoise', 'BSD-3-Clause', 'https://github.com/xiph/rnnoise'],
  ['libebur128', 'MIT', 'https://github.com/jiixyj/libebur128'], ['Signalsmith Stretch', 'MIT', 'https://github.com/Signalsmith-Audio/signalsmith-stretch'],
  ['Urbanist', 'SIL Open Font License 1.1', 'https://fonts.google.com/specimen/Urbanist'], ['VB-CABLE (VB-Audio)', 'Donationware, samostatná instalace', 'https://vb-cable.com'],
];
const HOTKEYS = [['mute', 'Ztlumit / zapnout mikrofon'], ['ab', 'Porovnání A/B'], ['nextProfile', 'Další profil'], ['replay', 'Uložit posledních 30 s'], ['stopAll', 'Zastavit všechny zvuky'], ['ptt', 'Push-to-talk (držet)']];

export default {
  mount(el) {
    const devCard = h('div', { class: 'card' }), monCard = h('div', { class: 'card' }), cableCard = h('div', { class: 'card' }), sysCard = h('div', { class: 'card' });
    const keysCard = h('div', { class: 'card' }), aboutCard = h('div', { class: 'card' });

    function renderDevices() {
      const s = store.state, d = s.devices, sel = s.selected;
      const opts = (list, auto) => [['', auto], ...list.map((n) => [n, n])];
      const lat = s.latency || {};
      devCard.replaceChildren(h('h2', {}, 'Zařízení'),
        h('label', { class: 'field' }, 'Mikrofon', select(opts(d.inputs, 'Výchozí mikrofon Windows'), sel.input, (v) => apply({ input: v }), 'Mikrofon')),
        h('label', { class: 'field' }, 'Kanál mikrofonu', select([['-1', 'Oba kanály (průměr)'], ['0', 'Levý / kanál 1'], ['1', 'Pravý / kanál 2']], String(sel.inputChannel), (v) => apply({ inputChannel: +v }), 'Kanál')),
        h('label', { class: 'field' }, 'Sluchátka (odposlech)', select(opts(d.outputs, 'Výchozí výstup Windows'), sel.monitorOutput, (v) => apply({ monitorOutput: v }), 'Sluchátka')),
        h('label', { class: 'field' }, 'Virtuální mikrofon (vysílání)', select(opts(d.outputs, 'Automaticky: CABLE Input'), sel.broadcastOutput, (v) => apply({ broadcastOutput: v }), 'Vysílání')),
        h('p', { class: 'note' }, 'Používá se: ' + (sel.broadcastResolved || 'nic') + ' · ' + (lat.deviceType || '') + ' · ' + (lat.sampleRate ? fmt.num(lat.sampleRate / 1000, 0) + ' kHz' : '') + (lat.bufferSamples ? ' · buffer ' + lat.bufferSamples : '') + (lat.denoiserActive === false ? ' · AI odšumění neběží (potřebuje 48 kHz)' : '')),
        h('label', { class: 'opt' }, toggle({ label: 'Režim nízké latence', checked: sel.lowLatency, onChange: async (v) => { const r = await call('setLowLatency', { on: v }); if (r.ok) store.setState(r.state); } }),
          h('span', {}, h('b', {}, 'Režim nízké latence'), h('br'), h('span', { class: 'note' }, 'WASAPI exclusive: nejmenší zpoždění odposlechu, ale mikrofon a sluchátka pak nemůže používat jiná aplikace.'))),
        h('button', { class: 'btn', style: 'justify-self:start', onclick: async () => { const r = await call('system.repairAudio'); if (r.ok) { toast('info', r.messageCs || 'Zařízení znovu otevřena.'); store.refresh(); } } }, 'Opravit zvuk'));
    }
    async function apply(a) { const r = await call('setDevices', a); if (r.ok) store.setState(r.state); }

    function renderMonitor() {
      const m = store.state.settings.monitor;
      monCard.replaceChildren(h('h2', {}, 'Odposlech'),
        h('label', { class: 'opt' }, toggle({ label: 'Odposlech zapnut', checked: m.enabled, onChange: (v) => setMon({ enabled: v }) }), h('span', {}, 'Slyšet se ve sluchátkách')),
        h('p', { class: 'note' }, 'Jen se sluchátky. S reproduktory by vznikla zpětná vazba (pískání).'),
        fader({ label: 'Hlasitost odposlechu', min: -60, max: 0, step: 0.5, value: m.volumeDb, def: -6, format: fmt.db, onInput: (v) => setMon({ volumeDb: v }) }),
        h('div', { class: 'field' }, h('span', { class: 'muted', style: 'font-size:13px' }, 'Co slyšíš'), seg([['direct', 'Přímý (nízká latence)'], ['broadcast', 'Jak tě slyší ostatní']], m.source, (v) => setMon({ source: v }), 'Zdroj odposlechu')));
    }
    async function setMon(a) { const r = await call('setMonitor', a); if (r.ok) store.state.settings.monitor = r.monitor; }

    function renderCable() {
      const ok = store.state.vbcableDetected;
      cableCard.replaceChildren(h('h2', {}, 'Virtuální mikrofon'),
        ok ? h('div', { class: 'report good' }, 'VB-CABLE je nainstalovaný. Hlasivka do něj posílá upravený hlas.')
          : h('div', { class: 'report bad' }, 'VB-CABLE nenalezen. Bez něj ostatní aplikace upravený hlas neuslyší.'),
        !ok && h('ol', { class: 'guide' }, h('li', {}, 'Stáhni VB-CABLE z ', h('a', { href: 'https://vb-cable.com', target: '_blank', rel: 'noopener', style: 'color:var(--lav)' }, 'vb-cable.com'), ' (zdarma, donationware).'), h('li', {}, 'Rozbal a spusť ', h('b', {}, 'VBCABLE_Setup_x64.exe'), ' jako správce.'), h('li', {}, 'Restartuj počítač a Hlasivku.')),
        h('h3', {}, 'Nastavení Discordu'),
        h('ol', { class: 'guide' }, h('li', {}, 'Discord → Nastavení → ', h('b', {}, 'Hlas a video'), '.'), h('li', {}, 'Vstupní zařízení: ', h('b', {}, 'CABLE Output (VB-Audio Virtual Cable)'), '.'),
          h('li', {}, 'Vypni v Discordu ', h('b', {}, 'potlačení šumu, echo cancellation a automatické nastavení zesílení'), ', Hlasivka to dělá líp.'), h('li', {}, 'Citlivost vstupu nastav ručně nízko, třeba −60 dB (gate řeší Hlasivka).')),
        h('p', { class: 'note' }, 'OBS: Zdroj zvukového vstupu → CABLE Output. Hlasivka musí běžet, jinak bude virtuální mikrofon potichu.'));
    }

    async function renderSystem() {
      const r = await hlas.call('system.get');
      const sup = r && r.ok !== false && r.error !== 'unknown_method';
      const st = sup ? r : { autostart: false, tray: true, globalHotkeys: false };
      const row = (label, sub, key, method) => h('label', { class: 'opt' },
        toggle({ label, checked: st[key], onChange: async (v) => { const x = await call(method, { on: v }); if (!x.ok) renderSystem(); } }), h('span', {}, h('b', {}, label), h('br'), h('span', { class: 'note' }, sub)));
      sysCard.replaceChildren(h('h2', {}, 'Systém'),
        sup ? h('div', { class: 'stack' },
          row('Spouštět s Windows', 'Hlasivka naběhne po přihlášení skrytá v oznamovací oblasti.', 'autostart', 'system.setAutostart'),
          row('Zavřením schovat do lišty', 'Křížek aplikaci neukončí, takže virtuální mikrofon dál funguje.', 'tray', 'system.setTray'),
          row('Globální zkratky', 'Zkratky fungují i ve hrách a jiných aplikacích.', 'globalHotkeys', 'system.setGlobalHotkeys'))
          : h('p', { class: 'muted' }, 'Systémová integrace je dostupná jen ve Windows verzi.'),
        h('h3', {}, 'Data'),
        h('div', { class: 'row' }, ...[['data', 'Složka dat'], ['profiles', 'Profily'], ['sounds', 'Zvuky'], ['replays', 'Záznamy']].map(([w, t]) => h('button', { class: 'btn small', onclick: () => call('openFolder', { which: w }) }, t))));
    }

    function renderKeys() {
      const hk = store.state.settings.hotkeys || {};
      keysCard.replaceChildren(h('h2', {}, 'Klávesové zkratky'), h('p', { class: 'note' }, 'Klikni do pole a stiskni kombinaci. Backspace zkratku smaže. Zkratky zvuků nastavíš v Soundboardu.'),
        ...HOTKEYS.map(([k, label]) => {
          const inp = h('input', { class: 'input', readonly: true, value: hk[k] || '', placeholder: 'nenastaveno', 'aria-label': label, style: 'width:180px' });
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

    aboutCard.append(h('h2', {}, 'O aplikaci'), h('p', { class: 'muted' }, 'Hlasivka ' + store.state.version + '. Osobní projekt Filipa Odvody. Všechno zpracování běží lokálně: žádný cloud, žádný účet.'),
      h('ul', { class: 'guide', style: 'list-style:none;padding:0' }, ...LIBS.map(([n, l, u]) => h('li', {}, h('a', { href: u, target: '_blank', rel: 'noopener', style: 'color:var(--lav)' }, n), ', ', l))));

    el.append(h('div', { class: 'head' }, h('div', {}, h('h1', {}, 'Nastavení'), h('p', {}, 'Zařízení, odposlech, virtuální mikrofon a systémová integrace.'))),
      h('div', { class: 'set' }, devCard, monCard, cableCard, sysCard, keysCard, aboutCard));
    store.on((w) => { if (w === 'state') { renderDevices(); renderMonitor(); renderCable(); renderKeys(); } });
    renderDevices(); renderMonitor(); renderCable(); renderKeys(); renderSystem();
  },
};
