import hlas from './bridge.js';
import { h, $, fmt, meter, seg, toast, modal } from './widgets.js';
import { ico } from './icons.js';
import studio from './studio.js';
import scenes from './scenes.js';
import soundtest from './soundtest.js';
import effects from './effects.js';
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
    this.state.dirty = true;
    clearTimeout(this._t);
    this._t = setTimeout(async () => {
      const r = await hlas.call('setParams', { params: this.state.profile.params });
      if (r.ok && r.params) this.state.profile.params = r.params;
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
  if (r && r.ok === false) toast('error', r.messageCs || 'Akce se nepovedla (' + (r.error || 'chyba') + ').');
  return r || { ok: false };
};
export { hlas };

// live data fan-out (meters/pitch come at 30 Hz)
export const live = { meters: null, pitch: null, subs: { meters: new Set(), pitch: new Set(), 'calib.level': new Set() } };
for (const ev of ['meters', 'pitch', 'calib.level']) hlas.on(ev, (p) => { live[ev] = p; live.subs[ev].forEach((f) => f(p)); });
hlas.on('state', (s) => store.setState(s));
hlas.on('toast', (t) => toast(t.kind || 'info', t.textCs));

// ---------------------------------------------------------------- shell ------------------------------------------------
const VIEWS = [
  ['studio', 'Studio', 'sliders-horizontal', studio],
  ['mixer', 'Mixer', 'audio-lines', mixer],
  ['sceny', 'Scény', 'layers-plus', scenes],
  ['test', 'Test zvuku', 'flask-conical', soundtest],
  ['efekty', 'Efekty', 'wand-sparkles', effects],
  ['soundboard', 'Soundboard', 'layout-grid', pads],
  ['nastaveni', 'Nastavení', 'settings-2', settings],
];

const navBtns = {};
const views = {};
function go(id) {
  for (const [vid] of VIEWS) {
    views[vid].hidden = vid !== id;
    navBtns[vid].toggleAttribute('aria-current', vid === id);
    if (vid === id) { navBtns[vid].setAttribute('aria-current', 'page'); views[vid].classList.remove('enter'); void views[vid].offsetWidth; views[vid].classList.add('enter'); }
  }
  VIEWS.find((v) => v[0] === id)[3].show?.();
  try { localStorage.setItem('hlas.view', id); } catch {}
  if (location.hash !== '#' + id) history.replaceState(null, '', '#' + id);
}
export const navigate = go;

function topBar() {
  const live1 = h('div', { class: 'live', role: 'status' }, h('i'), h('span', {}, 'Vysílání'));
  const prof = h('select', { 'aria-label': 'Profil', style: 'min-width:170px', onchange: async () => {
    const r = await call('profiles.load', { id: prof.value });
    if (r.ok) { store.state.profile = r.profile; store.state.currentId = r.profile.id; store.state.dirty = false; emitChange('state'); toast('info', 'Profil „' + r.profile.name + '“ je aktivní.'); }
  } });
  const ab = seg([[false, 'Hlasivka'], [true, 'Původní']], false, (v) => call('setBypass', { on: v }), 'Porovnání A/B');
  const mute = h('button', { class: 'btn', id: 'muteBtn', title: 'Ztlumit hlas ve vysílání', onclick: async () => {
    const r = await call('setMute', { on: !store.state.settings.mute });
    if (r.ok) { store.state.settings.mute = r.mute; paintMute(); }
  } });
  const paintMute = () => {
    const m = store.state.settings.mute;
    mute.innerHTML = ico(m ? 'mic-off' : 'mic', 18) + (m ? 'Ztlumeno' : 'Mikrofon');
    mute.classList.toggle('rec', m); mute.classList.toggle('dark', !m);
    mute.setAttribute('aria-pressed', String(m));
    live1.classList.toggle('muted', m);
    live1.lastChild.textContent = m ? 'Ztlumeno' : 'Vysílání';
  };
  const mIn = meter(), mOut = meter();
  const latM = h('b', {}, '–'), latB = h('b', {}, '–');
  const lat = h('span', { class: 'row full', style: 'gap:6px;flex-wrap:nowrap', title: 'Odhad zpoždění' }, h('span', { class: 'badge num' }, 'Odposlech ', latM), h('span', { class: 'badge num' }, 'Vysílání ', latB));
  const mini = h('button', { class: 'btn ghost small', title: 'Mini režim', 'aria-label': 'Mini režim', 'aria-pressed': 'false', html: ico('minimize-2', 18), onclick: () => {
    const on = !document.body.classList.contains('mini');
    document.body.classList.toggle('mini', on);
    mini.setAttribute('aria-pressed', String(on));
    mini.innerHTML = ico(on ? 'maximize-2' : 'minimize-2', 18);
  } });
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
    ab.set(!!s.settings.bypass);
    paintMute();
  });
  return h('header', { class: 'top' }, live1, prof, ab,
    h('div', { class: 'tmeters full', 'aria-label': 'Úrovně' }, h('span', {}, 'Vstup'), mIn, h('span', {}, 'Výstup'), mOut),
    h('div', { class: 'grow' }), lat, mute, mini);
}

async function boot() {
  const root = $('#app');
  const side = h('nav', { class: 'side', 'aria-label': 'Hlavní navigace' },
    h('div', { class: 'brand', html: '<svg width="40" height="40" viewBox="0 0 40 40" role="img" aria-label="Hlasivka"><rect width="40" height="40" rx="13" fill="#0f1115"/><rect x="9" y="17" width="3.6" height="6" rx="1.8" fill="#ff7a1a"/><rect x="15.5" y="12" width="3.6" height="16" rx="1.8" fill="#fff"/><rect x="22" y="9" width="3.6" height="22" rx="1.8" fill="#10b3a3"/><rect x="28.4" y="14" width="3.6" height="12" rx="1.8" fill="#7c5cff"/></svg>' }),
    h('button', { class: 'fab', title: 'Nová scéna', 'aria-label': 'Nová scéna', html: ico('plus', 24), onclick: () => { go('sceny'); window.dispatchEvent(new CustomEvent('hlas:newscene')); } }));
  const main = h('div', { class: 'main' }, topBar());
  for (const [id, label, icoName] of VIEWS) {
    navBtns[id] = h('button', { class: 'nav', onclick: () => go(id), 'aria-label': label, html: ico(icoName, 21) });
    navBtns[id].append(h('span', {}, label));
    side.append(navBtns[id]);
    views[id] = h('section', { class: 'view', id: 'v-' + id, 'aria-label': label, hidden: true });
    main.append(views[id]);
  }
  side.append(h('div', { class: 'spacer' }), h('div', { class: 'ver' }, ''));
  root.replaceChildren(h('div', { class: 'app' }, side, main));
  await store.refresh();
  if (!store.state) { root.append(h('p', { style: 'padding:24px' }, 'Nepodařilo se spojit s audio enginem.')); return; }
  side.querySelector('.ver').textContent = 'Verze ' + store.state.version + (hlas.mock ? ' (ukázková data)' : '');
  for (const [id, , , view] of VIEWS) view.mount(views[id]);
  emitChange('state');
  let start = location.hash.slice(1);
  try { start = start || localStorage.getItem('hlas.view'); } catch {}
  if (store.state.settings.firstRun) start = 'sceny';
  go(VIEWS.some((v) => v[0] === start) ? start : 'studio');
  addEventListener('hashchange', () => { const id = location.hash.slice(1); if (views[id]) go(id); });
  addEventListener('keydown', (e) => {
    if (e.target.closest('input,select,textarea')) return;
    if (e.ctrlKey && e.shiftKey && e.code === 'KeyM') { e.preventDefault(); $('#muteBtn')?.click(); }
  });
  window.__hlasModal = modal;
}
boot().catch((e) => { console.error(e); document.body.textContent = 'Chyba při spuštění UI: ' + e.message; });
