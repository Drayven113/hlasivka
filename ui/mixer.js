import { store, call, live, installCable, navigate } from './app.js';
import { h, fmt, fader, select, toggle, seg, modal, toast } from './widgets.js';
import { t } from './i18n.js';
import { ico } from './icons.js';
import { eqEditor } from './eq.js';

// Sonar-style mixer: Master (headphones), Main (games, music, browser), Chat (Discord, Teams) and Mic.
// Apps are dragged from the pool into Main or Chat. Every channel has its own EQ page with presets.

const CH = {
  master: { name: t('Sluchátka', 'Headphones'), icon: 'headphones', c: 'var(--ink)', db: 'masterDb', mute: 'masterMute', eq: 'masterEq' },
  media: { name: t('Hlavní', 'Main'), icon: 'gamepad-2', c: 'var(--media)', db: 'mediaDb', mute: 'mediaMute', eq: 'mediaEq', src: 'mediaSrc' },
  chat: { name: 'Chat', icon: 'message-circle', c: 'var(--chat)', db: 'chatDb', mute: 'chatMute', eq: 'chatEq', src: 'chatSrc' },
  mic: { name: 'Mic', icon: 'mic', c: 'var(--mic)', db: 'micDb' },
};

// ---------------------------------------------------------------- EQ presets -----------------------------------------
const PEAKS = [180, 400, 800, 1600, 3200, 6400];
const neutral = () => ({ on: true, hpfHz: 0, lowShelf: { freq: 120, gainDb: 0 }, highShelf: { freq: 8000, gainDb: 0 }, bands: PEAKS.map((f) => ({ on: true, freq: f, gainDb: 0, q: 1 })) });
const make = (fn) => () => { const e = neutral(); fn(e); return e; };
const pk = (e, i, freq, gainDb, q = 1) => { e.bands[i] = { on: true, freq, gainDb, q }; };
const PRESETS = {
  channel: [
    ['flat', t('Bez úprav', 'Flat'), make(() => {})],
    ['games', t('Hry: kroky a zvuky', 'Games: footsteps & cues'), make((e) => { e.lowShelf = { freq: 100, gainDb: -2 }; pk(e, 4, 2500, 4); e.highShelf = { freq: 8000, gainDb: 2 }; })],
    ['movies', t('Filmy: čistší dialogy', 'Movies: clearer dialogue'), make((e) => { pk(e, 1, 250, -2); pk(e, 4, 2800, 4, 0.8); e.highShelf = { freq: 10000, gainDb: 1 }; })],
    ['music', t('Hudba: plnější basy', 'Music: fuller bass'), make((e) => { e.lowShelf = { freq: 90, gainDb: 4 }; pk(e, 1, 400, -1.5); e.highShelf = { freq: 10000, gainDb: 2.5 }; })],
    ['voices', t('Hlasy: větší srozumitelnost', 'Voices: extra clarity'), make((e) => { e.hpfHz = 120; pk(e, 1, 300, -2); pk(e, 4, 3000, 5, 0.9); })],
    ['bass', t('Víc basů', 'More bass'), make((e) => { e.lowShelf = { freq: 110, gainDb: 6 }; pk(e, 0, 180, 2); })],
    ['night', t('Noční poslech (méně basů)', 'Night listening (less bass)'), make((e) => { e.lowShelf = { freq: 120, gainDb: -5 }; pk(e, 4, 2800, 2); })],
  ],
  mic: [
    ['flat', t('Čistý hlas', 'Clean voice'), make((e) => { e.hpfHz = 80; })],
    ['podcast', t('Podcast: plný hlas', 'Podcast: full voice'), make((e) => { e.hpfHz = 70; e.lowShelf = { freq: 140, gainDb: 2.5 }; pk(e, 1, 300, -2); pk(e, 4, 3500, 1.5); })],
    ['bright', t('Jasný hlas', 'Bright voice'), make((e) => { e.hpfHz = 90; pk(e, 1, 300, -2.5); pk(e, 4, 3500, 2.5); e.highShelf = { freq: 9000, gainDb: 2.5 }; })],
    ['call', t('Hovor: srozumitelnost', 'Call: clarity'), make((e) => { e.hpfHz = 120; pk(e, 1, 280, -3); pk(e, 4, 3000, 3); })],
  ],
};
const round = (e) => JSON.stringify(e, (k, v) => (typeof v === 'number' ? Math.round(v * 10) / 10 : v));
const clone = (x) => JSON.parse(JSON.stringify(x));

// Vertical fader: drag, wheel, arrow keys; double-click resets to 0 dB.
function vfader({ label, min, max, value, colour, onInput }) {
  const input = h('input', { type: 'range', min, max, step: 0.5, 'aria-label': label, style: '--c:' + colour });
  const val = h('div', { class: 'val' });
  const vm = h('i');
  const meterEl = h('div', { class: 'vm', style: '--c:' + colour, 'aria-hidden': 'true' }, vm);
  const set = (v, fire) => {
    input.value = v;
    input.style.setProperty('--p', (((v - min) / (max - min)) * 100).toFixed(1) + '%');
    val.textContent = (v > 0 ? '+' : '') + fmt.num(v, 1).replace(',0', '');
    input.setAttribute('aria-valuetext', fmt.db(v));
    if (fire) onInput(v);
  };
  input.addEventListener('input', () => set(+input.value, true));
  input.addEventListener('dblclick', () => set(0, true));
  input.addEventListener('wheel', (e) => { e.preventDefault(); set(Math.min(max, Math.max(min, +input.value - Math.sign(e.deltaY))), true); }, { passive: false });
  set(value, false);
  const el = h('div', { class: 'vf' }, val, input, meterEl);
  el.setValue = (v) => { if (document.activeElement !== input) set(v, false); };
  el.setLevel = (db) => { vm.style.height = Math.max(0, Math.min(100, ((db + 60) / 60) * 100)).toFixed(1) + '%'; };
  return el;
}

const appName = (exe) => { const n = exe.replace(/\.exe$/i, ''); return n.charAt(0).toUpperCase() + n.slice(1); };
const CHATTY = /discord|teams|zoom|skype|teamspeak|slack|telegram|whatsapp|signal|mumble|ventrilo/i;

export default {
  mount(el) {
    const M = () => store.state.mixer || {};
    let timer = null;
    const send = async (patch) => {
      Object.assign(store.state.mixer, patch);
      const r = await call('mixer.set', patch);
      if (r.ok) { store.state.mixer = r.mixer; store.state.latency = { ...store.state.latency, mediaOpen: r.mediaOpen, chatOpen: r.chatOpen }; paint(); }
    };
    const sendSoon = (patch) => { Object.assign(store.state.mixer, patch); clearTimeout(timer); timer = setTimeout(() => call('mixer.set', patch), 40); };

    // ------------------------------------------------------------ apps
    let apps = [];
    const srcOf = (k) => M()[CH[k].src] || [];
    const routed = (exe) => ['media', 'chat'].find((k) => srcOf(k).includes('app:' + exe)) || '';
    const cables = () => ['media', 'chat'].reduce((o, k) => ({ ...o, [k]: srcOf(k).filter((s) => !s.startsWith('app:')) }), {});
    async function route(exe, to) {
      const m = M(), patch = {};
      for (const k of ['media', 'chat']) patch[CH[k].src] = srcOf(k).filter((s) => s !== 'app:' + exe);
      if (to) patch[CH[to].src] = [...patch[CH[to].src], 'app:' + exe].slice(0, 4);
      const muted = (m.mutedApps || []).filter((x) => x !== exe);
      patch.mutedApps = to ? [...muted, exe] : muted;  // a routed app plays only through the mixer
      await send(patch);
      paintApps();
    }
    async function refreshApps() {
      const r = await call('mixer.apps', {});
      apps = (r && r.apps) || [];
      paintApps();
    }
    const chip = (exe, active, running) => {
      const k = routed(exe), muted = (M().mutedApps || []).includes(exe);
      const c = h('div', { class: 'chip' + (running ? '' : ' off') + (active ? ' live' : ''), draggable: 'true', title: running ? exe : exe + t(' (neběží)', ' (not running)') },
        h('span', { class: 'ic', html: ico(active ? 'volume-2' : 'volume', 14) }), h('span', { class: 'nm' }, appName(exe)),
        k && h('button', { class: 'cb', 'aria-pressed': String(muted), title: muted ? t('Původní zvuk aplikace je ztlumený, slyšíš ji jen přes Hlasivku. Klikni a zapneš ho zpátky.', 'The app\'s own sound is muted, you only hear it through Hlasivka. Click to turn it back on.') : t('Slyšíš ji dvakrát? Klikni a ztlumí se původní zvuk aplikace.', 'Hearing it twice? Click to mute the app\'s own sound.'),
          html: ico(muted ? 'volume-x' : 'volume-2', 14), onclick: (e) => { e.stopPropagation(); const cur = M().mutedApps || []; send({ mutedApps: muted ? cur.filter((x) => x !== exe) : [...cur, exe] }).then(paintApps); } }),
        h('button', { class: 'cb', title: k ? t('Přesunout jinam', 'Move to the next place') : t('Přidat do Hlavní nebo Chatu', 'Add to Main or Chat'), html: ico('arrow-left-right', 14),
          onclick: (e) => { e.stopPropagation(); const next = !k ? (CHATTY.test(exe) ? 'chat' : 'media') : k === 'media' ? 'chat' : ''; route(exe, next); } }));
      c.addEventListener('dragstart', (e) => { e.dataTransfer.setData('text/plain', exe); e.dataTransfer.effectAllowed = 'move'; c.classList.add('drag'); });
      c.addEventListener('dragend', () => c.classList.remove('drag'));
      return c;
    };
    const lanes = {};
    const lane = (key, hint) => {
      const box = h('div', { class: 'lane', 'aria-label': hint }, h('span', { class: 'hint' }, hint));
      box.addEventListener('dragover', (e) => { e.preventDefault(); box.classList.add('over'); });
      box.addEventListener('dragleave', () => box.classList.remove('over'));
      box.addEventListener('drop', (e) => { e.preventDefault(); box.classList.remove('over'); const exe = e.dataTransfer.getData('text/plain'); if (exe) route(exe, key === 'pool' ? '' : key); });
      lanes[key] = box;
      return box;
    };
    function paintApps() {
      const running = new Set(apps.map((a) => a.exe)), act = new Map(apps.map((a) => [a.exe, a.active]));
      for (const k of ['media', 'chat']) {
        const list = srcOf(k).filter((s) => s.startsWith('app:')).map((s) => s.slice(4));
        lanes[k].replaceChildren(...list.map((exe) => chip(exe, !!act.get(exe), running.has(exe))), ...(list.length ? [] : [h('span', { class: 'hint' }, t('Přetáhni sem aplikaci', 'Drag an app here'))]));
      }
      const free = apps.filter((a) => !routed(a.exe));
      lanes.pool.replaceChildren(...free.map((a) => chip(a.exe, a.active, true)), ...(free.length ? [] : [h('span', { class: 'hint' }, t('Pusť něco v aplikaci a objeví se tady', 'Play something in an app and it shows up here'))]));
    }

    // ------------------------------------------------------------ strips
    const strips = {};
    const muteBtn = (label, get, tog) => {
      const b = h('button', { class: 'mute', 'aria-label': label, onclick: tog });
      b.paint = () => { const m = get(); b.setAttribute('aria-pressed', String(m)); b.innerHTML = ico(m ? 'volume-x' : 'volume-2', 18); };
      return b;
    };
    const presetSel = (key) => {
      const s = select([['', '…']], '', (v) => { if (v) applyPreset(key, v); }, t('Předvolba', 'Preset'));
      strips[key].preset = s;
      return s;
    };
    function strip(key, extra) {
      const c = CH[key];
      const f = vfader({ label: c.name + ' ' + t('hlasitost', 'volume'), min: -60, max: 6, value: M()[c.db] ?? 0, colour: c.c, onInput: (v) => sendSoon({ [c.db]: v }) });
      const mute = key === 'mic'
        ? muteBtn(t('Ztlumit mikrofon', 'Mute mic'), () => !!store.state.settings.mute, async () => { const r = await call('setMute', { on: !store.state.settings.mute }); if (r.ok) { store.state.settings.mute = r.mute; store.setState(store.state); } })
        : muteBtn(t('Ztlumit ', 'Mute ') + c.name, () => !!M()[c.mute], () => send({ [c.mute]: !M()[c.mute] }));
      strips[key] = { f, mute };
      const eqBtn = h('button', { class: 'gear', 'aria-label': t('Ekvalizér a nastavení', 'Equalizer and settings'), title: t('Ekvalizér a nastavení', 'Equalizer and settings'), html: ico('sliders-horizontal', 18), onclick: () => showTab(key) });
      return h('section', { class: 'strip', 'aria-label': c.name },
        h('div', { class: 't' }, h('span', { class: 'ic', style: '--c:' + c.c, html: ico(c.icon, 20) }), h('h2', {}, key === 'master' ? 'Master' : c.name), eqBtn),
        h('div', { class: 'row1' }, h('span', { class: 'lbl' }, t('Předvolba', 'Preset')), presetSel(key)),
        extra.dev,
        f, h('div', { class: 'foot' }, h('span', { class: 'note' }, ''), mute),
        extra.apps);
    }

    const D = () => store.state.devices || {}, S = () => store.state.selected || {};
    const dev = (label, node) => h('div', { class: 'row1' }, h('span', { class: 'lbl' }, label), node);
    const masterDev = select([['', '…']], '', async (v) => { const r = await call('setDevices', { monitorOutput: v }); if (r.ok) store.setState(r.state); }, t('Sluchátka', 'Headphones'));
    const micDev = select([['', '…']], '', async (v) => { const r = await call('setDevices', { input: v }); if (r.ok) store.setState(r.state); }, t('Mikrofon', 'Microphone'));
    const status = { media: h('span', { class: 'note' }), chat: h('span', { class: 'note' }) };

    // mic quick switches (these belong to the active scene)
    const quick = (label, get, set) => {
      const sw = toggle({ label, checked: get(), onChange: (v) => store.edit((p) => set(p, v)) });
      const row = h('label', { class: 'opt qrow' }, sw, h('span', {}, label));
      row.sync = () => sw.set(get());
      return row;
    };
    const quicks = [
      quick(t('Odšumění', 'Noise removal'), () => store.params.denoise.on, (p, v) => { p.denoise.on = v; }),
      quick('Gate', () => store.params.gate.on, (p, v) => { p.gate.on = v; }),
      quick(t('Kompresor', 'Compressor'), () => store.params.comp.on, (p, v) => { p.comp.on = v; }),
      (() => {
        const sw = toggle({ label: t('Slyším se', 'Hear myself'), checked: false, onChange: async (v) => { const r = await call('setMonitor', { enabled: v }); if (r.ok) store.state.settings.monitor = r.monitor; } });
        const row = h('label', { class: 'opt qrow' }, sw, h('span', {}, t('Slyším se', 'Hear myself')));
        row.sync = () => sw.set(store.state.settings.monitor.enabled);
        return row;
      })(),
    ];

    const grid = h('div', { class: 'mixer' },
      strip('master', { dev: dev(t('Sluchátka', 'Headphones'), masterDev), apps: h('div', { class: 'applane' }, h('div', { class: 'ah' }, h('b', {}, t('Aplikace k přiřazení', 'Apps to be routed')), h('button', { class: 'btn small ghost', title: t('Obnovit seznam', 'Refresh the list'), html: ico('refresh-cw', 14), onclick: refreshApps })), lane('pool', '')) }),
      strip('media', { dev: dev(t('Stav', 'Status'), status.media), apps: h('div', { class: 'applane' }, h('div', { class: 'ah' }, h('b', {}, t('Aplikace', 'Apps'))), lane('media', '')) }),
      strip('chat', { dev: dev(t('Stav', 'Status'), status.chat), apps: h('div', { class: 'applane' }, h('div', { class: 'ah' }, h('b', {}, t('Aplikace', 'Apps'))), lane('chat', '')) }),
      strip('mic', { dev: dev(t('Mikrofon', 'Microphone'), micDev), apps: h('div', { class: 'applane' }, h('div', { class: 'ah' }, h('b', {}, t('Rychlé volby', 'Quick switches'))), h('div', { class: 'qlist' }, ...quicks)) }));

    const mix = fader({ label: 'ChatMix', min: -1, max: 1, step: 0.01, value: M().chatMix ?? 0, def: 0,
      format: (v) => (Math.abs(v) < 0.02 ? t('Vyrovnané', 'Balanced') : v < 0 ? t('Víc Hlavní', 'More Main') : t('Víc chatu', 'More chat')), onInput: (v) => sendSoon({ chatMix: v }) });
    const chatmix = h('div', { class: 'chatmix' },
      h('span', { class: 'row', style: 'gap:8px;color:var(--media);flex-wrap:nowrap', html: ico(CH.media.icon, 20) + '<b style="color:var(--ink)">' + t('Hlavní', 'Main') + '</b>' }),
      mix,
      h('span', { class: 'row', style: 'gap:8px;color:var(--chat);flex-wrap:nowrap', html: '<b style="color:var(--ink)">Chat</b>' + ico(CH.chat.icon, 20) }));

    // ------------------------------------------------------------ cables (optional, for everything from Windows)
    const findIn = (re) => (D().inputs || []).find((n) => re.test(n)) || '';
    const autoPick = () => {
      const patch = {};
      for (const [k, re] of [['media', /Hlasivka Media Return|CABLE-A Output/i], ['chat', /Hlasivka Chat Return|CABLE-B Output/i]]) {
        const want = findIn(re), key = CH[k].src, cur = srcOf(k), have = cur.filter((s) => !s.startsWith('app:')), apps2 = cur.filter((s) => s.startsWith('app:'));
        const next = [...(want ? [want] : []), ...apps2];
        if (JSON.stringify(next) !== JSON.stringify(cur) && (want || have.length)) patch[key] = next;
      }
      if (Object.keys(patch).length) send(patch);
    };
    const guide = h('details', { class: 'card' },
      h('summary', { style: 'cursor:pointer;font-weight:700;font-size:17px' }, t('Chci do mixeru dostat všechno ze systému', 'I want everything from Windows in the mixer')),
      h('div', { class: 'stack', style: 'margin-top:12px' },
        h('p', { class: 'muted' }, t('Aplikace, které přetáhneš, jdou do mixeru přímo. Aby jím procházel úplně všechen zvuk (i nové aplikace), potřebuješ dva extra virtuální kabely, VB-CABLE A+B. VB-Audio je dává jen po dobrovolném daru (od asi 5 €), takže je Hlasivka sama stáhnout nemůže. Otevři obchod, po daru stáhni zip, nech ho ve složce Stažené a klikni na „Nainstalovat stažený balíček“. Pak nastav výchozí výstup Windows na „Hlasivka Media“.',
          'Apps you drag go into the mixer directly. To pass all sound through it (new apps too) you need two extra virtual cables, VB-CABLE A+B. VB-Audio only gives them out after a voluntary donation (from about €5), so Hlasivka can\'t download them itself. Open the shop, download the zip after donating, leave it in Downloads and click "Install downloaded package". Then set the Windows default output to "Hlasivka Media".')),
        h('div', { class: 'row' },
          h('button', { class: 'btn', onclick: () => call('openLink', { url: 'https://shop.vb-audio.com/en/win-apps/12-vb-cable.html' }) }, ico('globe', 18), t('Otevřít obchod VB-Audio', 'Open the VB-Audio shop')),
          h('button', { class: 'btn primary', onclick: async () => { const r = await installCable(true); if (r.ok) autoPick(); } }, ico('download', 18), t('Nainstalovat stažený balíček', 'Install downloaded package')))));

    // ------------------------------------------------------------ detail pages (EQ, presets, extras)
    const pages = {};
    const userPresets = () => { try { return JSON.parse(M().presetsJson || '[]'); } catch { return []; } };
    const eqOf = (key) => (key === 'mic' ? store.params.eq : M()[CH[key].eq]);
    const editEq = (key, fn) => {
      if (key === 'mic') { store.edit((p) => fn(p.eq)); return; }
      const eq = M()[CH[key].eq]; fn(eq); sendSoon({ [CH[key].eq]: eq });
      pages[key]?.ed.redraw();
    };
    const listFor = (key) => (key === 'mic' ? PRESETS.mic : PRESETS.channel);
    function applyPreset(key, id) {
      const u = userPresets().find((p) => p.id === id);
      const eq = u ? clone(u.eq) : listFor(key).find((p) => p[0] === id)[2]();
      if (key === 'mic') eq.hpfHz = eq.hpfHz || 0;
      editEq(key, (e) => Object.assign(e, clone(eq)));
      paint();
    }
    function fillPresetSel(key, sel) {
      const cur = round(eqOf(key));
      const opts = [...listFor(key).map(([id, name, mk]) => [id, name, round(mk())]), ...userPresets().filter((p) => p.ch === (key === 'mic' ? 'mic' : 'ch')).map((p) => [p.id, '★ ' + p.name, round(p.eq)])];
      const hit = opts.find((o) => o[2] === cur);
      sel.replaceChildren(...[...(hit ? [] : [['', t('Vlastní', 'Custom')]]), ...opts].map(([v, x]) => h('option', { value: v }, x)));
      sel.value = hit ? hit[0] : '';
      return hit && userPresets().some((p) => p.id === hit[0]) ? hit[0] : '';
    }
    function savePreset(key) {
      const inp = h('input', { class: 'input', placeholder: t('Název předvolby', 'Preset name'), 'aria-label': t('Název předvolby', 'Preset name') });
      modal(t('Uložit předvolbu', 'Save preset'), h('label', { class: 'field' }, t('Název', 'Name'), inp), [[t('Zrušit', 'Cancel'), 'ghost'], [t('Uložit', 'Save'), 'primary', async () => {
        if (!inp.value.trim()) return false;
        await send({ presetsJson: JSON.stringify([...userPresets(), { id: 'u' + Date.now(), name: inp.value.trim(), ch: key === 'mic' ? 'mic' : 'ch', eq: clone(eqOf(key)) }]) });
        toast('info', t('Předvolba uložená.', 'Preset saved.'));
      }]]);
    }
    function macro(key, label, get, set) {
      const f = fader({ label, min: -12, max: 12, step: 0.5, value: get(), def: 0, format: fmt.db, onInput: (v) => editEq(key, (e) => set(e, v)) });
      f.refresh = () => f.setValue(get());
      return f;
    }
    function buildPage(key) {
      const c = CH[key];
      const sel = select([['', '…']], '', (v) => { if (v) applyPreset(key, v); }, t('Předvolba', 'Preset'));
      const del = h('button', { class: 'btn small ghost', title: t('Smazat vlastní předvolbu', 'Delete this custom preset'), html: ico('trash-2', 16), hidden: true });
      const ed = eqEditor({ get: () => eqOf(key), edit: (fn) => editEq(key, fn), on: (f) => store.on(f) });
      const onSw = toggle({ label: t('Ekvalizér zapnutý', 'Equalizer on'), checked: eqOf(key).on, onChange: (v) => editEq(key, (e) => { e.on = v; }) });
      const bass = macro(key, t('Basy', 'Bass'), () => eqOf(key).lowShelf.gainDb, (e, v) => { e.lowShelf.gainDb = v; });
      const voice = macro(key, t('Hlas', 'Voice'), () => eqOf(key).bands[3].gainDb, (e, v) => { Object.assign(e.bands[3], { on: true, freq: 1600, gainDb: v }); });
      const treble = macro(key, t('Výšky', 'Treble'), () => eqOf(key).highShelf.gainDb, (e, v) => { e.highShelf.gainDb = v; });
      del.onclick = async () => { const id = sel.value; await send({ presetsJson: JSON.stringify(userPresets().filter((p) => p.id !== id)) }); };
      const body = [
        h('div', { class: 'row between' }, h('div', { class: 'row' }, h('span', { class: 'ic', style: '--c:' + c.c, html: ico(c.icon, 22) }), h('h2', {}, c.name + ' · ' + t('ekvalizér', 'equalizer'))), h('label', { class: 'opt' }, onSw, h('span', {}, t('Zapnuto', 'On')))),
        h('div', { class: 'row' }, h('span', { class: 'lbl' }, t('Předvolba', 'Preset')), sel, h('button', { class: 'btn small', onclick: () => savePreset(key) }, ico('save', 16), t('Uložit jako', 'Save as')), del),
        ed,
        h('p', { class: 'note' }, t('Táhni body: vodorovně frekvence, svisle zisk, kolečkem myši šířku pásma, dvojklik vrátí bod na nulu. Až 8 pásem.', 'Drag points: horizontally frequency, vertically gain, mouse wheel for bandwidth, double-click resets a point. Up to 8 bands.')),
        h('div', { class: 'grid', style: 'grid-template-columns:repeat(auto-fit,minmax(200px,1fr))' }, bass, voice, treble),
      ];
      const extra = pageExtra(key);
      const page = h('div', { class: 'card stack epage', hidden: true }, ...body, ...extra.nodes);
      pages[key] = { page, sel, del, ed, onSw, macros: [bass, voice, treble], paint: () => { const own = fillPresetSel(key, sel); del.hidden = !own; onSw.set(eqOf(key).on); pages[key].macros.forEach((m) => m.refresh()); extra.paint?.(); ed.redraw(); } };
      return page;
    }
    function pageExtra(key) {
      if (key === 'master') {
        const m = () => store.state.settings.monitor;
        const setMon = async (a) => { const r = await call('setMonitor', a); if (r.ok) store.state.settings.monitor = r.monitor; };
        const mon = toggle({ label: t('Slyším se', 'Hear myself'), checked: m().enabled, onChange: (v) => setMon({ enabled: v }) });
        const vol = fader({ label: t('Hlasitost odposlechu', 'Monitor volume'), min: -60, max: 0, step: 0.5, value: m().volumeDb, def: -6, format: fmt.db, onInput: (v) => setMon({ volumeDb: v }) });
        const src = seg([['auto', 'Auto'], ['direct', t('Rychlý', 'Fast')], ['broadcast', t('Plný zvuk', 'Full sound')]], m().source, (v) => setMon({ source: v }), t('Co slyšíš', 'What you hear'));
        const low = toggle({ label: t('Nízké zpoždění', 'Low delay'), checked: !!S().lowLatency, onChange: async (v) => { const r = await call('setLowLatency', { on: v }); if (r.ok) store.setState(r.state); } });
        const bc = select([['', '…']], '', async (v) => { const r = await call('setDevices', { broadcastOutput: v }); if (r.ok) store.setState(r.state); }, t('Virtuální mikrofon', 'Virtual mic'));
        return { nodes: [h('h3', {}, t('Odposlech vlastního hlasu', 'Hearing yourself')),
          h('label', { class: 'opt' }, mon, h('span', {}, t('Slyšet se ve sluchátkách (jen se sluchátky, s reproduktory by pískalo)', 'Hear yourself in the headphones (headphones only, speakers would howl)'))), vol,
          h('div', { class: 'field' }, h('span', { class: 'muted', style: 'font-size:13px' }, t('Co slyšíš', 'What you hear')), src),
          h('p', { class: 'note' }, t('Auto: bez efektů slyšíš rychlou verzi, s efekty plný zvuk, jak tě slyší ostatní.', 'Auto: without effects you hear the fast version, with effects the full sound others hear.')),
          h('label', { class: 'opt' }, low, h('span', {}, t('Nízké zpoždění odposlechu', 'Low monitor delay'))),
          h('label', { class: 'field' }, t('Virtuální mikrofon (vysílání)', 'Virtual mic (broadcast)'), bc)],
        paint: () => {
          mon.set(m().enabled); vol.setValue(m().volumeDb); src.set(m().source); low.set(!!S().lowLatency);
          const list = ['', ...(D().outputs || [])];
          bc.replaceChildren(...list.map((n) => h('option', { value: n }, n || t('Automaticky: Hlasivka Mic', 'Automatic: Hlasivka Mic'))));
          bc.value = S().broadcastOutput || '';
        } };
      }
      if (key === 'media') {
        const share = toggle({ label: t('Hlavní i do mikrofonu', 'Main into the mic'), checked: !!M().shareMedia, onChange: (v) => send({ shareMedia: v }) });
        const shareF = fader({ label: t('Hlasitost v mikrofonu', 'Level in the mic'), min: -40, max: 0, step: 1, value: M().shareDb ?? -12, def: -12, format: fmt.db, onInput: (v) => sendSoon({ shareDb: v }) });
        const duck = toggle({ label: t('Ztlumit Hlavní, když mluvíš', 'Lower Main while you speak'), checked: !!M().duck, onChange: (v) => send({ duck: v }) });
        const duckF = fader({ label: t('O kolik se ztlumí', 'How far it drops'), min: -20, max: -6, step: 1, value: M().duckDb ?? -12, def: -12, format: fmt.db, onInput: (v) => sendSoon({ duckDb: v }) });
        return { nodes: [h('h3', {}, t('Hra nebo hudba a tvůj hlas', 'Game or music and your voice')),
          h('label', { class: 'opt' }, duck, h('span', {}, h('b', {}, t('Ducking: hra a hudba se ztlumí pod tvým hlasem', 'Ducking: game and music dip under your voice')), h('br'), h('span', { class: 'note' }, t('Když začneš mluvit, ztlumí se a po pauze se pomalu vrátí.', 'When you start talking it dips and slowly comes back after a pause.')))), duckF,
          h('label', { class: 'opt' }, share, h('span', {}, h('b', {}, t('Poslat Hlavní i do virtuálního mikrofonu', 'Send Main to the virtual mic too')), h('br'), h('span', { class: 'note' }, t('Ostatní (Discord, stream) uslyší tvoji hudbu nebo hru k hlasu.', 'Others (Discord, stream) hear your music or game with your voice.')))), shareF],
        paint: () => { share.set(M().shareMedia); shareF.setValue(M().shareDb ?? -12); duck.set(M().duck); duckF.setValue(M().duckDb ?? -12); } };
      }
      if (key === 'mic') {
        const chan = select([['-1', t('Oba kanály (průměr)', 'Both channels (average)')], ['0', t('Levý / kanál 1', 'Left / channel 1')], ['1', t('Pravý / kanál 2', 'Right / channel 2')]], '-1', async (v) => { const r = await call('setDevices', { inputChannel: +v }); if (r.ok) store.setState(r.state); }, t('Kanál mikrofonu', 'Mic channel'));
        return { nodes: [h('p', { class: 'note' }, t('Ekvalizér mikrofonu patří k aktivní scéně. Odšumění, gate, kompresor a další jsou ve Studiu.', 'The mic equalizer belongs to the active scene. Noise removal, gate, compressor and more are in the Studio.')),
          h('div', { class: 'row' }, h('button', { class: 'btn', onclick: () => navigate('studio') }, ico('sliders-horizontal', 18), t('Otevřít Studio', 'Open the Studio'))),
          h('label', { class: 'field' }, t('Kanál mikrofonu', 'Mic channel'), chan)],
        paint: () => { chan.value = String(S().inputChannel ?? -1); } };
      }
      return { nodes: [] };
    }

    // ------------------------------------------------------------ tabs
    const tabs = h('div', { class: 'mtabs', role: 'tablist' });
    const tabBtns = {};
    let cur = 'mix';
    const holder = h('div', {});
    function showTab(k) {
      cur = k;
      for (const id in tabBtns) tabBtns[id].setAttribute('aria-selected', String(id === k));
      mixView.hidden = k !== 'mix';
      for (const id in pages) pages[id].page.hidden = id !== k;
      if (pages[k]) { pages[k].paint(); requestAnimationFrame(() => pages[k].ed.redraw()); }
    }
    for (const [k, label] of [['mix', 'Mixer'], ['master', CH.master.name], ['media', CH.media.name], ['chat', 'Chat'], ['mic', 'Mic']]) {
      tabBtns[k] = h('button', { role: 'tab', 'aria-selected': 'false', onclick: () => showTab(k) }, label);
      tabs.append(tabBtns[k]);
    }
    const mixView = h('div', {}, grid, chatmix, h('div', { style: 'height:14px' }), guide);
    for (const k of ['master', 'media', 'chat', 'mic']) holder.append(buildPage(k));

    // ------------------------------------------------------------ paint
    function paint() {
      const m = M(), s = store.state;
      for (const k of ['master', 'media', 'chat', 'mic']) {
        strips[k].f.setValue(m[CH[k].db] ?? 0); strips[k].mute.paint();
        const sel = strips[k].preset, own = fillPresetSel(k, sel); void own;
      }
      mix.setValue(m.chatMix ?? 0);
      const opts = (list, auto) => [['', auto], ...(list || []).map((n) => [n, n])];
      masterDev.replaceChildren(...opts(D().speakers || D().outputs, t('Výchozí výstup Windows', 'Windows default output')).map(([v, x]) => h('option', { value: v }, x)));
      masterDev.value = S().monitorOutput || '';
      micDev.replaceChildren(...opts(D().inputs, t('Výchozí mikrofon Windows', 'Windows default mic')).map(([v, x]) => h('option', { value: v }, x)));
      micDev.value = S().input || '';
      for (const k of ['media', 'chat']) {
        const n = srcOf(k).length, open = k === 'media' ? s.latency.mediaOpen : s.latency.chatOpen;
        status[k].textContent = !n ? t('Zatím nic nepřiřazeno', 'Nothing assigned yet') : open ? t('Připojeno', 'Connected') : t('Zdroj neodpovídá', 'Source not responding');
      }
      quicks.forEach((q) => q.sync());
      if (pages[cur]) pages[cur].paint();
      paintApps();
    }
    live.subs.meters.add((m) => {
      if (el.offsetParent === null) return;
      strips.media.f.setLevel(m.mediaPeakDb ?? -120);
      strips.chat.f.setLevel(m.chatPeakDb ?? -120);
      strips.mic.f.setLevel(m.broadcastPeakDb);
      strips.master.f.setLevel(Math.max(m.monitorPeakDb, m.mediaPeakDb ?? -120, m.chatPeakDb ?? -120));
    });
    store.on((w) => {
      if (w !== 'state') return;
      autoPick();
      paint();
    });
    setInterval(() => { if (el.offsetParent !== null && cur === 'mix') refreshApps(); }, 3000);

    el.append(h('div', { class: 'head' }, h('div', {}, h('h1', {}, 'Mixer'), h('p', {}, t('Přetáhni aplikaci z Masteru do Hlavní nebo Chatu. Každý kanál má vlastní ekvalizér a předvolby, Master upravuje zvuk do sluchátek.', 'Drag an app from Master into Main or Chat. Every channel has its own equalizer and presets, Master shapes the sound in your headphones.')))),
      tabs, mixView, holder);
    if (!store.state.mixer) store.state.mixer = {};
    showTab('mix');
    autoPick();
    paint();
    refreshApps();
  },
};
