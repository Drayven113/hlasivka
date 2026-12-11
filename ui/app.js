import hlas from './bridge.js';
import { h, $, fmt, meter, toast, modal } from './widgets.js';
import { ico } from './icons.js';
import { t, getLang, setLang } from './i18n.js';
import studio from './studio.js';
import scenes from './scenes.js';
import soundtest from './soundtest.js';
import effects, { quickList } from './effects.js';
import pads from './pads.js';
import mixer from './mixer.js';
import settings from './settings.js';

// ---------------------------------------------------------------- store ------------------------------------------------
const listeners = new Set();
export const store = {
  state: null,
  get params() { return this.state.profile.params; },
  // Mutate params locally, re-render subscribers, send to the engine debounced (~30 ms).
  edit(mutate) {
    mutate(this.state.profile.params);
    this.state.dirty = true;  // optimistic, the engine answers whether the params really differ from the saved scene
    clearTimeout(this._t);
    this._t = setTimeout(async () => {
      const r = await hlas.call('setParams', { params: this.state.profile.params });
      if (r.ok && r.params) this.state.profile.params = r.params;
      if (r.ok && typeof r.dirty === 'boolean') this.state.dirty = r.dirty;
    }, 30);
    emitChange('params');
  },
  async refresh() {
    const r = await hlas.call('getState');
    if (r.ok) { this.state = r; emitChange('state'); }
  },
  setState(s) { if (s) { this.state = s; emitChange('state'); } },
  on(fn) { listeners.add(fn); return () => listeners.delete(fn); },
};
const emitChange = (what) => listeners.forEach((fn) => fn(what));
export const call = async (method, args) => {
  const r = await hlas.call(method, args);
  if (r && r.ok === false) toast('error', r.messageCs || t('Akce se nepovedla (', 'Something went wrong (') + (r.error || 'error') + ').');
  return r || { ok: false };
};
export { hlas };

// live data fan-out (meters/pitch come at 30 Hz)
export const live = { meters: null, pitch: null, subs: { meters: new Set(), pitch: new Set(), 'calib.level': new Set() } };
for (const ev of ['meters', 'pitch', 'calib.level']) hlas.on(ev, (p) => { live[ev] = p; live.subs[ev].forEach((f) => f(p)); });
hlas.on('state', (s) => store.setState(s));
hlas.on('toast', (x) => toast(x.kind || 'info', x.textCs));
hlas.on('confirmQuit', async () => { if (!store.state?.dirty || (await askUnsaved()) !== 'stay') hlas.call('window.quitNow', {}); });

// Scene switching used by the top bar, the widget and the studio row.
// Unsaved scene edits: resolves 'save' | 'discard' | 'stay' (closing the box counts as 'stay').
function askUnsaved() {
  return new Promise((done) => {
    const name = store.state.profile.name;
    modal(t('Neuložené změny', 'Unsaved changes'), h('p', {}, t('Scéna „', 'Scene "') + name + t('“ má neuložené změny. Chceš je uložit?', '" has unsaved changes. Do you want to save them?')), [
      [t('Zůstat', 'Stay'), 'ghost', () => done('stay')],
      [t('Zahodit', 'Discard'), '', () => done('discard')],
      [t('Uložit', 'Save'), 'primary', async () => {
        const r = await call('profiles.save');
        if (r.ok) { store.state.dirty = false; store.setState(store.state); toast('info', t('Scéna uložena.', 'Scene saved.')); }
        done(r.ok ? 'save' : 'stay');
      }]], () => done('stay'));
  });
}
const EDITING = new Set(['studio', 'efekty']);  // the views that change the active scene
let curView = '';
// Throws away unsaved edits: the saved scene is loaded again, so the engine and the screen are back to what was saved.
async function discardChanges() {
  const r = await hlas.call('profiles.load', { id: store.state.currentId });
  if (r.ok) await store.refresh();
}
export async function loadScene(id) {
  if (store.state.dirty && id !== store.state.currentId && (await askUnsaved()) === 'stay') return;
  const r = await call('profiles.load', { id });
  if (r.ok) { await store.refresh(); toast('info', t('Scéna „', 'Scene "') + r.profile.name + t('“ je aktivní.', '" is active.')); }
}
export async function hearEffects() {
  const m = store.state.settings.monitor;
  if (!m || m.source !== 'direct') return;  // Auto and Full sound already play effects
  const r = await hlas.call('setMonitor', { source: 'auto' });
  if (r.ok) { store.state.settings.monitor = r.monitor; toast('info', t('Odposlech přepnut na Auto, aby byly efekty slyšet.', 'Monitor switched to Auto so you can hear the effects.')); }
}
export async function toggleMute() {
  const r = await call('setMute', { on: !store.state.settings.mute });
  if (r.ok) { store.state.settings.mute = r.mute; emitChange('state'); }
}

// ---------------------------------------------------------------- shell ------------------------------------------------
const VIEWS = [
  ['studio', t('Studio', 'Studio'), 'sliders-horizontal', studio],
  ['mixer', t('Mixer', 'Mixer'), 'audio-lines', mixer],
  ['sceny', t('Scény', 'Scenes'), 'layers-plus', scenes],
  ['efekty', t('Efekty', 'Effects'), 'wand-sparkles', effects],
  ['soundboard', t('Soundboard', 'Soundboard'), 'layout-grid', pads],
  ['test', t('Kontrola mikrofonu', 'Mic check'), 'flask-conical', soundtest],
  ['nastaveni', t('Nastavení', 'Settings'), 'settings-2', settings],
];

const navBtns = {};
const views = {};
// App-style tooltips: the native title bubble is replaced by one styled element (title moves to data-tip while hovered).
(() => {
  const tip = h('div', { class: 'tip', role: 'tooltip' });
  let cur = null, timer = 0;
  const hide = () => { clearTimeout(timer); tip.classList.remove('on'); if (cur) { cur.setAttribute('title', cur.dataset.tip || ''); cur = null; } };
  document.addEventListener('mouseover', (e) => {
    const el = e.target.closest && e.target.closest('[title]');
    if (!el || el === cur || !el.getAttribute('title')) return;
    hide();
    cur = el; el.dataset.tip = el.getAttribute('title'); el.removeAttribute('title');
    timer = setTimeout(() => {
      tip.textContent = el.dataset.tip; tip.classList.add('on');
      const r = el.getBoundingClientRect(), w = tip.offsetWidth, hh = tip.offsetHeight;
      const x = Math.max(8, Math.min(innerWidth - w - 8, r.left + r.width / 2 - w / 2));
      const y = r.bottom + 8 + hh > innerHeight ? Math.max(8, r.top - hh - 8) : r.bottom + 8;
      tip.style.left = x + 'px'; tip.style.top = y + 'px';
    }, 350);
  });
  document.addEventListener('mouseout', (e) => { if (cur && !cur.contains(e.relatedTarget)) hide(); });
  document.addEventListener('mousedown', hide);
  document.body.append(tip);
})();

function go(id) {
  curView = id;
  if (document.body.classList.contains('mini')) setMini(false);
  for (const [vid] of VIEWS) {
    views[vid].hidden = vid !== id;
    navBtns[vid].toggleAttribute('aria-current', vid === id);
    if (vid === id) { navBtns[vid].setAttribute('aria-current', 'page'); views[vid].classList.remove('enter'); void views[vid].offsetWidth; views[vid].classList.add('enter'); }
  }
  VIEWS.find((v) => v[0] === id)[3].show?.();
  try { localStorage.setItem('hlas.view', id); } catch {}
  if (location.hash !== '#' + id) history.replaceState(null, '', '#' + id);
}
// Leaving the editor with unsaved changes asks first.
export async function navigate(id) {
  if (store.state?.dirty && EDITING.has(curView) && !EDITING.has(id)) {
    const a = await askUnsaved();
    if (a === 'stay') return;
    if (a === 'discard') await discardChanges();
  }
  go(id);
}

// Window chrome: the native frame is off, so dragging, min/max/close and the mini widget go through window.* calls.
const win = (cmd, a) => hlas.call('window.' + cmd, a || {});
function titleBar() {
  const drag = h('div', { class: 'drag' }, h('img', { src: 'icon-64.png', alt: '' }), h('b', {}, 'Hlasivka'), h('span', { class: 'ver' }, ''));
  drag.addEventListener('mousedown', (e) => { if (e.button === 0 && e.detail === 1) win('drag'); });
  drag.addEventListener('dblclick', () => win('toggleMaximize'));
  const b = (icon, label, fn, cls = '') => h('button', { class: 'wbtn ' + cls, 'aria-label': label, title: label, html: ico(icon, 16), onclick: fn });
  const widgetBtn = h('button', { class: 'wpill', title: t('Malý overlay, vždy navrchu', 'Small overlay, always on top'), onclick: () => setMini(true) },
    h('span', { html: ico('picture-in-picture-2', 15) }), t('Widget', 'Widget'));
  return h('header', { class: 'titlebar' }, drag, widgetBtn,
    b('minus', t('Minimalizovat', 'Minimise'), () => win('minimize')),
    b('x', t('Zavřít', 'Close'), () => win('close'), 'close'));
}

function setMini(on) {
  document.body.classList.toggle('mini', on);
  document.body.classList.remove('popopen');
  win('mini', { on });
}

// Mini widget: live dot + in/out meters, scene, soundboard, mic effects, latency, mute, expand.
function widget() {
  const dot = h('i', { class: 'dot' });
  const mIn = meter(), mOut = meter();
  const sceneName = h('span', { class: 'sn' });
  const sceneBtn = h('button', { class: 'wsel', 'aria-label': t('Scéna', 'Scene'), onclick: () => pop('scene') }, sceneName, h('span', { html: ico('chevron-down', 14) }));
  const lat = h('div', { class: 'lat num' });
  const box = h('div', { class: 'popbox', role: 'menu' });
  let popKind = null;
  const pop = (kind) => {
    const open = popKind !== kind || !document.body.classList.contains('popopen');
    popKind = open ? kind : null;
    document.body.classList.toggle('popopen', open);
    box.classList.toggle('list', kind === 'scene');
    const rows = kind === 'scene' ? Math.min(store.state.profiles.length, 5) : 0;
    win('mini', { on: true, height: open ? (kind === 'scene' ? 84 + 20 + rows * 42 : 232) : 84 });
    if (!open) return;
    if (kind === 'pads') {
      const list = store.state.pads || [];
      box.replaceChildren(...(list.length ? list.map((p) => h('button', { onclick: () => call('pads.play', { id: p.id }) }, ico('play', 14), p.name))
        : [h('p', { class: 'muted', style: 'grid-column:1/-1;padding:8px' }, t('Zatím žádné zvuky. Přidej je v Soundboardu.', 'No sounds yet. Add some in the Soundboard.'))]),
        h('button', { onclick: () => call('pads.stopAll') }, ico('square', 14), t('Zastavit vše', 'Stop all')));
    } else if (kind === 'scene') renderScenes();
    else renderFx();
  };
  const renderScenes = () => box.replaceChildren(...store.state.profiles.map((p) =>
    h('button', { 'aria-pressed': String(p.id === store.state.currentId), onclick: async () => { await loadScene(p.id); pop('scene'); } }, p.name)));
  const renderFx = () => box.replaceChildren(...quickList().map(([, name, icon, apply, active]) =>
    h('button', { 'aria-pressed': String(active()), onclick: () => { store.edit(apply); hearEffects(); renderFx(); } }, ico(icon, 14), name)));
  const btn = (icon, label, fn) => h('button', { class: 'wb', 'aria-label': label, title: label, html: ico(icon, 17), onclick: fn });
  const mute = btn('mic', t('Ztlumit mikrofon', 'Mute mic'), toggleMute);
  const grip = h('div', { class: 'grip' }, h('img', { src: 'icon-64.png', alt: 'Hlasivka' }), dot);
  grip.addEventListener('mousedown', (e) => { if (e.button === 0) win('drag'); });
  live.subs.meters.add((m) => {
    if (!document.body.classList.contains('mini')) return;
    mIn.set(m.inputPeakDb); mOut.set(m.broadcastPeakDb);
    dot.classList.toggle('on', !store.state.settings.mute && m.broadcastPeakDb > -70);
    dot.classList.toggle('muted', !!store.state.settings.mute);
    lat.innerHTML = t('Odposlech ', 'Monitor ') + '<b>' + fmt.num(m.monitorLatencyMs, 0) + ' ms</b><br>' + t('Vysílání ', 'Broadcast ') + '<b>' + fmt.num(m.broadcastLatencyMs, 0) + ' ms</b>';
  });
  store.on(() => {
    const s = store.state;
    const cur = s.profiles.find((p) => p.id === s.currentId);
    sceneName.textContent = cur ? cur.name : '';
    mute.setAttribute('aria-pressed', String(!!s.settings.mute));
    mute.innerHTML = ico(s.settings.mute ? 'mic-off' : 'mic', 17);
    if (popKind === 'scene') renderScenes();
  });
  const bar = h('div', { class: 'widget', role: 'toolbar', 'aria-label': 'Hlasivka widget' }, grip,
    h('div', { class: 'lv', title: t('Vstup / výstup', 'In / out') }, mIn, mOut), sceneBtn,
    btn('layout-grid', 'Soundboard', () => pop('pads')), btn('wand-sparkles', t('Efekty na mikrofon', 'Mic effects'), () => pop('fx')),
    lat, h('div', { style: 'flex:1' }), mute, btn('maximize-2', t('Zpět do aplikace', 'Back to the app'), () => setMini(false)));
  // The list sits outside the bar: the bar's backdrop blur would clip a fixed child.
  return h('div', { style: 'display:contents' }, bar, box);
}


function topBar() {
  const live1 = h('div', { class: 'live', role: 'status' }, h('i'), h('span', {}, t('Vysílání', 'On air')));
  const prof = h('select', { 'aria-label': t('Scéna', 'Scene'), style: 'min-width:170px', onchange: () => loadScene(prof.value) });
  const mute = h('button', { class: 'btn', id: 'muteBtn', title: t('Ztlumit mikrofon (nic se nesnímá)', 'Mute the mic (nothing is captured)'), onclick: toggleMute });
  const paintMute = () => {
    const m = store.state.settings.mute;
    mute.innerHTML = ico(m ? 'mic-off' : 'mic', 18) + (m ? t('Ztlumeno', 'Muted') : t('Mikrofon', 'Mic'));
    mute.classList.toggle('rec', m); mute.classList.toggle('dark', !m);
    mute.setAttribute('aria-pressed', String(m));
    live1.classList.toggle('muted', m);
    live1.lastChild.textContent = m ? t('Ztlumeno', 'Muted') : t('Vysílání', 'On air');
  };
  const feed = h('button', { class: 'btn', id: 'feedBtn', title: t('Mic feed: do vysílání jde tvůj hlas i všechno, co přehráváš (Média). Ostatní tě slyší i s hudbou nebo hrou.', 'Mic feed: your voice plus everything you play (Media) goes on air. Others hear you with your music or game.'),
    onclick: async () => { const on = !(store.state.mixer || {}).shareMedia; const r = await call('mixer.set', { shareMedia: on }); if (r.ok) { store.state.mixer = r.mixer; emitChange('state'); } } });
  const paintFeed = () => { const on = !!(store.state.mixer || {}).shareMedia; feed.innerHTML = ico('tv-minimal-play', 18) + 'Mic feed'; feed.classList.toggle('dark', on); feed.setAttribute('aria-pressed', String(on)); };
  const mIn = meter(), mOut = meter();
  const latM = h('b', {}, '–'), latB = h('b', {}, '–');
  const lat = h('span', { class: 'row full', style: 'gap:6px;flex-wrap:nowrap', title: t('Odhad zpoždění', 'Estimated latency') },
    h('span', { class: 'badge num' }, t('Odposlech ', 'Monitor '), latM), h('span', { class: 'badge num' }, t('Vysílání ', 'Broadcast '), latB));
  live.subs.meters.add((m) => {
    mIn.set(m.inputPeakDb); mOut.set(m.broadcastPeakDb);
    live1.classList.toggle('on', !m.muted && m.broadcastPeakDb > -70);
    latM.textContent = fmt.num(m.monitorLatencyMs, 0) + ' ms'; latB.textContent = fmt.num(m.broadcastLatencyMs, 0) + ' ms';
    lat.classList.toggle('warn', m.secondaryUnderruns > 0);
  });
  store.on(() => {
    const s = store.state;
    prof.replaceChildren(...s.profiles.map((p) => h('option', { value: p.id }, p.name)));
    prof.value = s.currentId;
    paintMute(); paintFeed();
  });
  return h('header', { class: 'top' }, live1, prof,
    h('div', { class: 'tmeters full', 'aria-label': t('Úrovně', 'Levels') }, h('span', {}, t('Vstup', 'In')), mIn, h('span', {}, t('Výstup', 'Out')), mOut),
    h('div', { class: 'grow' }), lat, feed, mute);
}

// ---------------------------------------------------------------- onboarding ------------------------------------------
function askLanguage() {
  return new Promise((done) => {
    const pick = async (l) => { close(); await call('setSettings', { language: l }); setLang(l); done(l); };
    const close = modal('Hlasivka', h('div', { class: 'stack' },
      h('p', { class: 'muted' }, 'Choose your language · Vyber si jazyk'),
      h('div', { class: 'langpick' },
        h('button', { onclick: () => pick('en') }, h('b', {}, 'English'), h('span', { class: 'note' }, 'Use English')),
        h('button', { onclick: () => pick('cs') }, h('b', {}, 'Čeština'), h('span', { class: 'note' }, 'Používat česky')))), []);
  });
}

// First start: walk the user through tuning their main (talking) scene to their own mic.
function firstRunSetup() {
  const close = modal(t('Vítej v Hlasivce', 'Welcome to Hlasivka'), h('div', { class: 'stack' },
    h('p', {}, t('Pojďme nastavit tvůj hlavní mikrofon. Zabere to asi minutu: chvíli budeš potichu, pak přečteš krátký text a Hlasivka podle toho nastaví zvuk přesně pro tvůj mikrofon a místnost.',
      'Let\'s set up your main mic. It takes about a minute: stay quiet for a moment, then read a short text, and Hlasivka tunes the sound exactly to your mic and room.'))),
  [[t('Později', 'Later'), 'ghost', () => { call('setSettings', { firstRun: false }); }],
   [t('Začít nastavení', 'Start setup'), 'primary', () => { call('setSettings', { firstRun: false }); go('sceny'); window.dispatchEvent(new CustomEvent('hlas:setup', { detail: 'talk' })); }]]);
  return close;
}

export async function installCable(ab = false) {
  toast('info', t('Připravuju virtuální mikrofon…', 'Setting up the virtual mic…'));
  const r = await call('system.installCable', { ab });
  if (r.ok) { toast('info', r.messageCs); await store.refresh(); }
  return r;
}

function cableBanner() {
  const s = store.state;
  if (s.vbcableDetected || hlas.mock && !s.cableAutoInstall) return null;
  const b = h('div', { class: 'banner', role: 'status' },
    h('span', { class: 'ic', html: ico('mic-vocal', 20) }),
    h('div', {}, h('b', {}, t('Ještě chybí virtuální mikrofon', 'The virtual mic is still missing')),
      h('p', {}, t('Bez něj Discord ani hry upravený hlas neuslyší. Hlasivka si ho stáhne a nastaví sama, ty jen potvrdíš okna Windows.',
        'Without it Discord and games can\'t hear your processed voice. Hlasivka downloads and sets it up for you, you just confirm the Windows prompts.'))),
    h('div', { class: 'row', style: 'flex-wrap:nowrap' },
      s.cableAutoInstall !== false && h('button', { class: 'btn primary small', onclick: async () => { const r = await installCable(false); if (r.ok) b.remove(); } }, ico('download', 16), t('Nastavit automaticky', 'Set up automatically')),
      h('button', { class: 'btn ghost small', style: 'color:#d7e3fc', onclick: () => b.remove() }, t('Později', 'Later'))));
  return b;
}

async function checkUpdate(bannerHost) {
  const r = await hlas.call('update.check');
  if (!r || !r.ok || !r.available) return;
  const b = h('div', { class: 'banner', role: 'status' },
    h('span', { class: 'ic', html: ico('cloud-download', 20) }),
    h('div', {}, h('b', {}, t('Nová verze ', 'New version ') + r.version), h('p', {}, t('Stáhnu ji a nainstaluju, aplikace se sama restartuje.', 'I\'ll download and install it, the app restarts by itself.'))),
    h('div', { class: 'row', style: 'flex-wrap:nowrap' },
      h('button', { class: 'btn primary small', onclick: async (e) => {
        e.currentTarget.disabled = true;
        toast('info', t('Stahuju aktualizaci…', 'Downloading the update…'));
        await call('update.install');
      } }, ico('download', 16), t('Aktualizovat', 'Update')),
      h('button', { class: 'btn ghost small', style: 'color:#d7e3fc', onclick: () => b.remove() }, t('Později', 'Later'))));
  bannerHost.prepend(b);
}

// Tells the native loading window the UI is drawn (once is enough, later calls are ignored).
const ready = () => { try { call('window.ready', {}); } catch {} };
async function boot() {
  const root = $('#app');
  const side = h('nav', { class: 'side', 'aria-label': t('Hlavní navigace', 'Main navigation') },
    h('img', { class: 'sidelogo', src: 'icon-64.png', alt: '' }));
  const banners = h('div', { class: 'banners' });
  const main = h('div', { class: 'main' }, h('div', {}, banners, topBar()));
  for (const [id, label, icoName] of VIEWS) {
    navBtns[id] = h('button', { class: 'nav', onclick: () => navigate(id), 'aria-label': label, html: ico(icoName, 21) });
    navBtns[id].append(h('span', {}, label));
    side.append(navBtns[id]);
    views[id] = h('section', { class: 'view', id: 'v-' + id, 'aria-label': label, hidden: true });
    main.append(views[id]);
  }
  root.replaceChildren(titleBar(), h('div', { class: 'app' }, side, main), widget());
  await store.refresh();
  if (!store.state) { ready(); root.append(h('p', { style: 'padding:24px' }, t('Nepodařilo se spojit s audio enginem.', 'Could not reach the audio engine.'))); return; }
  // The engine is the source of truth for the language (it also translates its own messages).
  if (store.state.settings.lang && store.state.settings.lang !== getLang()) { ready(); setLang(store.state.settings.lang); return; }
  $('.titlebar .ver').textContent = 'v' + store.state.version + (hlas.mock ? ' · demo' : '');
  for (const [id, , , view] of VIEWS) view.mount(views[id]);
  emitChange('state');
  let start = location.hash.slice(1);
  try { start = start || localStorage.getItem('hlas.view'); } catch {}
  if (store.state.settings.firstRun) start = 'sceny';
  go(VIEWS.some((v) => v[0] === start) ? start : 'studio');
  addEventListener('hashchange', () => { const id = location.hash.slice(1); if (views[id]) go(id); });
  addEventListener('keydown', (e) => {
    if (e.target.closest('input,select,textarea')) return;
    if (e.ctrlKey && e.shiftKey && e.code === 'KeyM') { e.preventDefault(); toggleMute(); }
  });
  ready();  // the native loading window closes, the app window fades in
  if (store.state.settings.firstRun && !store.state.settings.language) await askLanguage();
  if (store.state.settings.firstRun) firstRunSetup();
  const cb = cableBanner();
  if (cb) banners.append(cb);
  checkUpdate(banners);
  window.__hlasModal = modal;
}
boot().catch((e) => { console.error(e); ready(); document.body.textContent = 'UI error: ' + e.message; });
