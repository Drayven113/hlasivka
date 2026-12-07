import hlas from './bridge.js';
import { h, $, fmt, meter, seg, toast, modal, icon } from './widgets.js';
import studio from './studio.js';
import assistant from './assistant.js';
import effects from './effects.js';
import pads from './pads.js';
import mixer from './mixer.js';
import coach from './coach.js';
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
  ['studio', 'Studio', '<path d="M4 6h10M18 6h2M4 12h4M12 12h8M4 18h12M20 18h0"/><rect x="14" y="4" width="4" height="4" rx="1"/><rect x="8" y="10" width="4" height="4" rx="1"/><rect x="16" y="16" width="4" height="4" rx="1"/>', studio],
  ['mixer', 'Mixer', '<path d="M6 4v16M12 4v16M18 4v16"/><rect x="3.5" y="13" width="5" height="3" rx="1.5"/><rect x="9.5" y="7" width="5" height="3" rx="1.5"/><rect x="15.5" y="11" width="5" height="3" rx="1.5"/>', mixer],
  ['asistent', 'Asistent', '<path d="M4 20 15 9"/><path d="M14 4v3M18.5 5.5l-2 2M20 10h-3M12 7l1-1M17 12l1 1"/>', assistant],
  ['efekty', 'Efekty', '<path d="M3 12h3l3-7 4 14 3-9 2 2h3"/>', effects],
  ['soundboard', 'Soundboard', '<rect x="4" y="4" width="7" height="7" rx="1.5"/><rect x="13" y="4" width="7" height="7" rx="1.5"/><rect x="4" y="13" width="7" height="7" rx="1.5"/><rect x="13" y="13" width="7" height="7" rx="1.5"/>', pads],
  ['coach', 'Voice Coach', '<path d="M9 18V6l10-2v12"/><rect x="5" y="15" width="4" height="5" rx="2"/><rect x="15" y="13" width="4" height="5" rx="2"/>', coach],
  ['nastaveni', 'Nastavení', '<path d="M4 7h7M15 7h5M4 17h3M11 17h9"/><path d="M13 4v6M9 14v6"/>', settings],
];

const navBtns = {};
const views = {};
function go(id) {
  for (const [vid] of VIEWS) {
    views[vid].hidden = vid !== id;
    navBtns[vid].toggleAttribute('aria-current', vid === id);
    if (vid === id) navBtns[vid].setAttribute('aria-current', 'page');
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
    mute.innerHTML = icon(m ? '<path d="M9 9v3a3 3 0 0 0 5 2.2M15 9.3V6a3 3 0 0 0-5.9-.8"/><path d="M5 11a7 7 0 0 0 11.5 5.3M19 11a7 7 0 0 1-.4 2.3M12 18v3M3 3l18 18"/>' : '<rect x="9" y="3" width="6" height="11" rx="3"/><path d="M5 11a7 7 0 0 0 14 0M12 18v3"/>') + (m ? 'Ztlumeno' : 'Mikrofon');
    mute.classList.toggle('rec', m);
    mute.setAttribute('aria-pressed', String(m));
    live1.classList.toggle('muted', m);
    live1.lastChild.textContent = m ? 'Ztlumeno' : 'Vysílání';
  };
  const mIn = meter(), mOut = meter();
  const latM = h('b', {}, '–'), latB = h('b', {}, '–');
  const lat = h('span', { class: 'row full', style: 'gap:6px;flex-wrap:nowrap', title: 'Odhad zpoždění' }, h('span', { class: 'badge num' }, 'Odposlech ', latM), h('span', { class: 'badge num' }, 'Vysílání ', latB));
  const mini = h('button', { class: 'btn ghost small', title: 'Mini režim', 'aria-pressed': 'false', onclick: () => {
    const on = !document.body.classList.contains('mini');
    document.body.classList.toggle('mini', on);
    mini.setAttribute('aria-pressed', String(on));
    mini.textContent = on ? 'Plný režim' : 'Mini';
  } }, 'Mini');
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
    h('div', { class: 'brand' }, h('span', { html: '<svg width="34" height="34" viewBox="0 0 34 34" aria-label="Hlasivka" role="img"><rect width="34" height="34" rx="17" fill="#151816"/><rect x="8" y="14" width="3" height="6" rx="1.5" fill="#7c6cf2"/><rect x="13" y="10" width="3" height="14" rx="1.5" fill="#fff"/><rect x="18" y="8" width="3" height="18" rx="1.5" fill="#0fa595"/><rect x="23" y="12" width="3" height="10" rx="1.5" fill="#fff"/></svg>' })));
  const main = h('div', { class: 'main' }, topBar());
  for (const [id, label, ico, view] of VIEWS) {
    navBtns[id] = h('button', { class: 'nav', onclick: () => go(id), title: label, html: icon(ico) });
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
  if (store.state.settings.firstRun) start = 'asistent';
  go(VIEWS.some((v) => v[0] === start) ? start : 'studio');
  addEventListener('hashchange', () => { const id = location.hash.slice(1); if (views[id]) go(id); });
  addEventListener('keydown', (e) => {
    if (e.target.closest('input,select,textarea')) return;
    if (e.ctrlKey && e.shiftKey && e.code === 'KeyM') { e.preventDefault(); $('#muteBtn')?.click(); }
  });
  window.__hlasModal = modal;
}
boot().catch((e) => { console.error(e); document.body.textContent = 'Chyba při spuštění UI: ' + e.message; });
