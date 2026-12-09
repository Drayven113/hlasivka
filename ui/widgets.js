// Small DOM helpers and controls shared by all views.
import { t, getLang } from './i18n.js';
const dec = (s) => (getLang() === 'cs' ? s.replace('.', ',') : s);
export const $ = (s, r = document) => r.querySelector(s);

export function h(tag, attrs = {}, ...kids) {
  const e = document.createElement(tag);
  for (const [k, v] of Object.entries(attrs || {})) {
    if (v == null || v === false) continue;
    if (k === 'class') e.className = v;
    else if (k === 'style') e.style.cssText = v;
    else if (k.startsWith('on')) e.addEventListener(k.slice(2), v);
    else if (k === 'html') e.innerHTML = v;
    else e.setAttribute(k, v === true ? '' : v);
  }
  for (const k of kids.flat()) {
    if (k == null || k === false) continue;
    if (typeof k === 'string' && k.startsWith('<svg')) e.insertAdjacentHTML('beforeend', k);  // icons from icons.js
    else e.append(k.nodeType ? k : document.createTextNode(String(k)));
  }
  return e;
}

export const fmt = {
  db: (v, d = 1) => (v <= -119 ? '−∞' : (v > 0 ? '+' : v < 0 ? '−' : '') + dec(Math.abs(v).toFixed(d))) + ' dB',
  num: (v, d = 1) => (v < 0 ? '−' : '') + dec(Math.abs(v).toFixed(d)),
  hz: (v) => (v >= 1000 ? fmt.num(v / 1000, v >= 10000 ? 0 : 1) + ' kHz' : Math.round(v) + ' Hz'),
  ms: (v) => fmt.num(v, v < 10 ? 1 : 0) + ' ms',
  pct: (v) => Math.round(v * 100) + ' %',
};

// Horizontal fader with label + value readout. Keyboard: arrows (fine with shift), Home/End; double-click resets.
export function fader({ label, min, max, step = 0.1, value, def = value, format = (v) => fmt.num(v), onInput, big = false, log = false, title }) {
  const toPos = (v) => (log ? Math.log(v / min) / Math.log(max / min) : (v - min) / (max - min));
  const fromPos = (p) => (log ? min * (max / min) ** p : min + p * (max - min));
  const input = h('input', { type: 'range', min: 0, max: 1000, step: 1, 'aria-label': label, title });
  const out = h('b', {}, '');
  const set = (v, fire) => {
    v = Math.min(max, Math.max(min, v));
    if (!log) v = Math.round(v / step) * step;
    input.value = Math.round(toPos(v) * 1000);
    input.style.setProperty('--p', (toPos(v) * 100).toFixed(1) + '%');
    out.textContent = format(v);
    input.setAttribute('aria-valuetext', format(v));
    if (fire) onInput?.(v);
    cur = v;
  };
  let cur = value;
  input.addEventListener('input', () => set(fromPos(input.value / 1000), true));
  input.addEventListener('dblclick', () => set(def, true));
  const el = h('div', { class: 'fader' + (big ? ' big' : '') }, h('div', { class: 'lbl' }, h('span', {}, label), out), input);
  set(value, false);
  el.setValue = (v) => set(v, false);
  el.getValue = () => cur;
  return el;
}

export function toggle({ label, checked, onChange }) {
  const input = h('input', { type: 'checkbox', 'aria-label': label });
  input.checked = !!checked;
  input.addEventListener('change', () => onChange?.(input.checked));
  const el = h('label', { class: 'sw', title: label }, input, h('span'));
  el.set = (v) => { input.checked = !!v; };
  return el;
}

export function seg(options, value, onChange, label) {
  const el = h('div', { class: 'seg', role: 'group', 'aria-label': label });
  const btns = options.map(([v, text]) => h('button', { type: 'button', 'aria-pressed': String(v === value), onclick: () => { set(v); onChange(v); } }, text));
  const set = (v) => btns.forEach((b, i) => b.setAttribute('aria-pressed', String(options[i][0] === v)));
  el.append(...btns);
  el.set = set;
  return el;
}

export function select(options, value, onChange, label) {
  const el = h('select', { 'aria-label': label });
  for (const [v, text] of options) el.append(h('option', { value: v }, text));
  el.value = value;
  el.addEventListener('change', () => onChange(el.value));
  return el;
}

// Level meter bar: -60..0 dB → width; red above -1 dB.
export function meter() {
  const i = h('i');
  const el = h('div', { class: 'mbar', role: 'meter', 'aria-valuemin': -60, 'aria-valuemax': 0 }, i);
  el.set = (db) => {
    const p = Math.max(0, Math.min(1, (db + 60) / 60));
    i.style.width = (p * 100).toFixed(1) + '%';
    i.classList.toggle('hot', db > -1);
  };
  return el;
}

export function grMeter(maxDb = 12) {
  const i = h('i');
  const el = h('div', { class: 'gr', title: t('Redukce zisku', 'Gain reduction') }, i);
  el.set = (db) => { i.style.width = Math.min(100, (Math.abs(db) / maxDb) * 100).toFixed(1) + '%'; };
  return el;
}

export function toast(kind, text) {
  let box = $('.toasts');
  if (!box) document.body.append((box = h('div', { class: 'toasts', 'aria-live': 'polite' })));
  const t = h('div', { class: 'toast ' + kind, role: kind === 'error' ? 'alert' : 'status' }, text);
  box.append(t);
  setTimeout(() => t.remove(), kind === 'error' ? 7000 : 4000);
}

export function modal(title, body, actions, onClose) {
  const close = () => { wrap.remove(); onClose?.(); };
  const wrap = h('div', { class: 'modal', onclick: (e) => e.target === wrap && close() },
    h('div', { class: 'card', role: 'dialog', 'aria-modal': 'true', 'aria-label': title }, h('h2', {}, title), body,
      h('div', { class: 'row', style: 'justify-content:flex-end' }, ...actions.map(([text, cls, fn]) => h('button', { class: 'btn ' + cls, onclick: async () => { if ((await fn?.()) !== false) close(); } }, text)))));
  wrap.addEventListener('keydown', (e) => e.key === 'Escape' && close());
  document.body.append(wrap);
  wrap.querySelector('input,button')?.focus();
  return close;
}

// Canvas sized to its box in device pixels; returns ctx and size each frame.
export function fitCanvas(c) {
  const r = c.getBoundingClientRect();
  const dpr = window.devicePixelRatio || 1;
  const w = Math.max(1, Math.round(r.width * dpr)), hh = Math.max(1, Math.round(r.height * dpr));
  if (c.width !== w || c.height !== hh) { c.width = w; c.height = hh; }
  return { ctx: c.getContext('2d'), w, h: hh, dpr };
}

export const NOTE = getLang() === 'cs' ? ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'B', 'H'] : ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
export const noteName = (midi) => NOTE[((Math.round(midi) % 12) + 12) % 12] + (Math.floor(Math.round(midi) / 12) - 1);

export const icon = (d, extra = '') => `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true" ${extra}>${d}</svg>`;

// Knob: cushioned white cap with a coloured value arc (270° sweep). Drag up/down (shift = fine), wheel, arrow keys,
// Home/End; double-click resets. role=slider for screen readers.
export function knob({ label, min, max, step = 0.1, value, def = value, format = (v) => fmt.num(v), onInput, size = 104, colour = 'var(--orange)', log = false }) {
  const toPos = (v) => (log ? Math.log(v / min) / Math.log(max / min) : (v - min) / (max - min));
  const fromPos = (p) => (log ? min * (max / min) ** p : min + p * (max - min));
  const R = size / 2, r = R - 14, cx = R, cy = R, a0 = 135, sweep = 270;
  const pt = (deg, rad) => [cx + rad * Math.cos((deg * Math.PI) / 180), cy + rad * Math.sin((deg * Math.PI) / 180)];
  const arcD = (p) => {
    const a1 = a0 + Math.max(0.001, p) * sweep, [x0, y0] = pt(a0, r + 7), [x1, y1] = pt(a1, r + 7);
    return `M${x0.toFixed(2)} ${y0.toFixed(2)} A${r + 7} ${r + 7} 0 ${a1 - a0 > 180 ? 1 : 0} 1 ${x1.toFixed(2)} ${y1.toFixed(2)}`;
  };
  let ticks = '';
  for (let i = 0; i <= 26; i++) { const a = a0 + (i / 26) * sweep, [x0, y0] = pt(a, R - 2), [x1, y1] = pt(a, R - (i % 13 ? 5 : 8)); ticks += `<line class="tick" x1="${x0.toFixed(1)}" y1="${y0.toFixed(1)}" x2="${x1.toFixed(1)}" y2="${y1.toFixed(1)}"/>`; }
  const svgNS = 'http://www.w3.org/2000/svg';
  const svg = document.createElementNS(svgNS, 'svg');
  svg.setAttribute('width', size); svg.setAttribute('height', size); svg.setAttribute('viewBox', `0 0 ${size} ${size}`);
  svg.innerHTML = `${ticks}<path class="track" d="${arcD(1)}"/><path class="arc" d=""/><circle class="cap" cx="${cx}" cy="${cy}" r="${r}"/><circle class="dot" r="${Math.max(3, size / 26)}"/>`;
  const arc = svg.querySelector('.arc'), dot = svg.querySelector('.dot');
  const val = h('div', { class: 'val' }), lab = h('div', { class: 'lab' }, label);
  const el = h('div', { class: 'knob', role: 'slider', tabindex: 0, 'aria-label': label, 'aria-valuemin': min, 'aria-valuemax': max, style: '--c:' + colour }, svg, val, lab);
  let cur = value;
  const set = (v, fire) => {
    v = Math.min(max, Math.max(min, v));
    if (!log) v = Math.round(v / step) * step;
    cur = v;
    const p = Math.min(1, Math.max(0, toPos(v)));
    arc.setAttribute('d', arcD(p));
    const [dx, dy] = pt(a0 + p * sweep, r - 12);
    dot.setAttribute('cx', dx.toFixed(2)); dot.setAttribute('cy', dy.toFixed(2));
    val.textContent = format(v);
    el.setAttribute('aria-valuenow', String(v)); el.setAttribute('aria-valuetext', format(v));
    if (fire) onInput?.(v);
  };
  let drag = null;
  el.addEventListener('pointerdown', (e) => { drag = { y: e.clientY, p: toPos(cur) }; el.setPointerCapture(e.pointerId); el.focus(); });
  el.addEventListener('pointermove', (e) => { if (drag) set(fromPos(Math.min(1, Math.max(0, drag.p + ((drag.y - e.clientY) / 220) * (e.shiftKey ? 0.2 : 1)))), true); });
  el.addEventListener('pointerup', () => { drag = null; });
  el.addEventListener('dblclick', () => set(def, true));
  el.addEventListener('wheel', (e) => { e.preventDefault(); set(fromPos(Math.min(1, Math.max(0, toPos(cur) - Math.sign(e.deltaY) * 0.02))), true); }, { passive: false });
  el.addEventListener('keydown', (e) => {
    const d = { ArrowUp: 1, ArrowRight: 1, ArrowDown: -1, ArrowLeft: -1 }[e.key];
    if (d) { e.preventDefault(); set(fromPos(Math.min(1, Math.max(0, toPos(cur) + d * (e.shiftKey ? 0.005 : 0.02)))), true); }
    else if (e.key === 'Home') set(min, true); else if (e.key === 'End') set(max, true);
  });
  set(value, false);
  el.setValue = (v) => { if (!drag) set(v, false); };
  el.getValue = () => cur;
  return el;
}

// Native <select> popups can't be themed in WebView2, so every select gets a themed dropdown in front of it.
// The real <select> stays (hidden) as the source of truth: views keep using .value, options and 'change' as before.
const enhanced = new Set();
let openList = null;
const closeList = () => { if (openList) { openList.remove(); openList = null; } };
addEventListener('mousedown', (e) => { if (openList && !openList.contains(e.target) && !e.target.closest('.dd')) closeList(); }, true);
addEventListener('keydown', (e) => { if (e.key === 'Escape') closeList(); });
addEventListener('blur', closeList);
addEventListener('scroll', closeList, true);

function enhance(sel) {
  if (sel.dataset.dd) return;
  sel.dataset.dd = '1';
  const label = h('span', {});
  const btn = h('button', { type: 'button', 'aria-haspopup': 'listbox', 'aria-label': sel.getAttribute('aria-label') || '' }, label, h('i', { html: '<svg viewBox="0 0 24 24" width="16" height="16" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round"><path d="m6 9 6 6 6-6"/></svg>' }));
  const wrap = h('div', { class: 'dd', style: sel.style.cssText }, btn);
  sel.style.display = 'none';
  sel.after(wrap);
  const sync = () => { const o = sel.options[sel.selectedIndex]; const tx = o ? o.textContent : ''; if (label.textContent !== tx) label.textContent = tx; btn.disabled = sel.disabled; };
  sel.addEventListener('change', sync);
  new MutationObserver(sync).observe(sel, { childList: true, subtree: true, attributes: true });
  sel._ddSync = sync;
  enhanced.add(sel);
  sync();
  btn.addEventListener('click', () => {
    if (openList) { closeList(); return; }
    const r = btn.getBoundingClientRect();
    const list = h('div', { class: 'ddlist', role: 'listbox' }, ...[...sel.options].map((o, i) => h('button', { type: 'button', role: 'option', 'aria-selected': String(i === sel.selectedIndex),
      onclick: () => { sel.value = o.value; sel.dispatchEvent(new Event('change', { bubbles: true })); sync(); closeList(); btn.focus(); } }, o.textContent)));
    document.body.append(list);
    const below = innerHeight - r.bottom - 8, h0 = Math.min(list.scrollHeight, 320);
    list.style.left = Math.min(r.left, innerWidth - Math.max(r.width, 200) - 8) + 'px';
    list.style.minWidth = r.width + 'px';
    list.style.top = (below >= h0 || below > r.top ? r.bottom + 6 : r.top - h0 - 6) + 'px';
    openList = list;
    (list.querySelector('[aria-selected=true]') || list.firstChild)?.focus();
  });
}
// Programmatic `select.value = x` fires no event, so labels are re-synced on a light timer.
setInterval(() => enhanced.forEach((s) => (s.isConnected ? s._ddSync() : enhanced.delete(s))), 250);
new MutationObserver(() => document.querySelectorAll('select:not([data-dd])').forEach(enhance)).observe(document.documentElement, { childList: true, subtree: true });
