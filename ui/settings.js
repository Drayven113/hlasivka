import { store, call, hlas, installCable } from './app.js';
import { ico } from './icons.js';
import { t, getLang, setLang } from './i18n.js';
import { h, toggle, seg } from './widgets.js';

const LIBS = [
  ['JUCE 9', 'AGPLv3', 'https://juce.com'], ['Hlasivka', 'AGPLv3', 'https://github.com/Drayven113/hlasivka'], ['RNNoise', 'BSD-3-Clause', 'https://github.com/xiph/rnnoise'],
  ['libebur128', 'MIT', 'https://github.com/jiixyj/libebur128'], ['Signalsmith Stretch', 'MIT', 'https://github.com/Signalsmith-Audio/signalsmith-stretch'],
  ['Urbanist', 'SIL Open Font License 1.1', 'https://fonts.google.com/specimen/Urbanist'], ['VB-CABLE (VB-Audio)', t('Donationware, samostatná instalace', 'Donationware, separate install'), 'https://vb-cable.com'], ['Lucide icons', 'ISC', 'https://lucide.dev'],
];
const HOTKEYS = [['mute', t('Ztlumit / zapnout mikrofon', 'Mute / unmute mic')], ['nextProfile', t('Další scéna', 'Next scene')], ['stopAll', t('Zastavit všechny zvuky', 'Stop all sounds')]];

export default {
  mount(el) {
    const cableCard = h('div', { class: 'card' }), sysCard = h('div', { class: 'card' });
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

    function renderCable() {
      const ok = store.state.vbcableDetected;
      cableCard.replaceChildren(h('h2', {}, t('Virtuální mikrofon', 'Virtual mic')),
        ok ? h('div', { class: 'report good' }, t('Virtuální mikrofon běží. Hlasivka do něj posílá upravený hlas.', 'The virtual mic is running. Hlasivka sends your processed voice into it.'))
          : h('div', { class: 'report bad' }, t('Virtuální mikrofon chybí. Bez něj ostatní aplikace upravený hlas neuslyší.', 'The virtual mic is missing. Without it other apps can\'t hear your processed voice.')),
        h('div', { class: 'row' },
          h('button', { class: 'btn ' + (ok ? '' : 'primary'), onclick: () => installCable(false) }, ico('download', 18), ok ? t('Opravit virtuální mikrofon', 'Repair the virtual mic') : t('Nastavit automaticky', 'Set up automatically')),
          h('button', { class: 'btn ghost', onclick: () => installCable(true) }, t('Nainstalovat A+B pro Mixer', 'Install A+B for the Mixer'))),
        h('p', { class: 'note' }, t('Hlasivka stáhne oficiální VB-CABLE, nainstaluje ho a ve Windows ho uvidíš jako „Hlasivka Mic“. „Nainstalovat A+B pro Mixer“ přidá i „Hlasivka Media“ a „Hlasivka Chat“. Windows se zeptá na oprávnění a ovladač, obojí potvrď.',
          'Hlasivka downloads the official VB-CABLE, installs it and Windows shows it as "Hlasivka Mic". "Install A+B for the Mixer" also adds "Hlasivka Media" and "Hlasivka Chat". Windows asks for permission and about the driver; confirm both.')),
        h('p', { class: 'note' }, t('VB-CABLE je donationware od VB-Audio (vb-cable.com). Když ti slouží, podpoř autora dobrovolným příspěvkem. Hlasivka ho nenese s sebou, stahuje ho přímo od VB-Audio.', 'VB-CABLE is donationware by VB-Audio (vb-cable.com). If it works for you, support the author with a voluntary donation. Hlasivka doesn\'t ship it, it downloads it directly from VB-Audio.')),
        h('details', {}, h('summary', { style: 'cursor:pointer;font-weight:700' }, t('Jak to nastavit v Discordu, OBS, Zoomu a Teamsu', 'Setting it up in Discord, OBS, Zoom and Teams')),
        h('ol', { class: 'guide' }, h('li', {}, t('Discord → Nastavení → ', 'Discord → Settings → '), h('b', {}, t('Hlas a video', 'Voice & Video')), '.'), h('li', {}, t('Vstupní zařízení: ', 'Input device: '), h('b', {}, 'Hlasivka Mic'), '.'),
          h('li', {}, t('Vypni v Discordu ', 'Turn off Discord\'s '), h('b', {}, t('potlačení šumu, echo cancellation a automatické zesílení', 'noise suppression, echo cancellation and automatic gain')), t(', Hlasivka to dělá líp.', ', Hlasivka does it better.')),
          h('li', {}, t('Citlivost vstupu nastav ručně nízko, třeba −60 dB (gate řeší Hlasivka).', 'Set input sensitivity manually low, e.g. −60 dB (Hlasivka handles the gate).'))),
        h('p', { class: 'note' }, t('OBS: Zdroj zvukového vstupu → Hlasivka Mic. Hlasivka musí běžet, jinak bude virtuální mikrofon potichu.', 'OBS: Audio input capture → Hlasivka Mic. Hlasivka has to be running or the virtual mic stays silent.')),
        h('p', { class: 'note' }, t('Zoom: Nastavení → Zvuk → Pokročilé → zapni Původní zvuk (Original Sound) a mikrofon nastav na Hlasivka Mic. Teams: v zařízeních vyber Hlasivka Mic a potlačení šumu dej na Nízké nebo Vypnuto.', 'Zoom: Settings → Audio → Advanced → turn on Original Sound and pick Hlasivka Mic. Teams: pick Hlasivka Mic in the device settings and set noise suppression to Low or Off.'))));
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
        h('div', { class: 'row' }, ...[['data', t('Složka dat', 'Data folder')], ['profiles', t('Scény', 'Scenes')], ['sounds', t('Zvuky', 'Sounds')]].map(([w, t]) => h('button', { class: 'btn small', onclick: () => call('openFolder', { which: w }) }, t))));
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

    el.append(h('div', { class: 'head' }, h('div', {}, h('h1', {}, t('Nastavení', 'Settings')), h('p', {}, t('Zařízení a odposlech najdeš v Mixeru. Tady zbylo jen to, co se nastavuje jednou.', 'Devices and monitoring live in the Mixer. Only the set-once things are left here.')))),
      h('div', { class: 'set' }, cableCard, langCard, sysCard, keysCard, aboutCard));
    store.on((w) => { if (w === 'state') { renderCable(); renderKeys(); } });
    renderCable(); renderKeys(); renderSystem();
  },
};
