// Small DOM helpers and controls shared by all views.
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
  for (const k of kids.flat()) if (k != null && k !== false) e.append(k.nodeType ? k : document.createTextNode(String(k)));
  return e;
}

export const fmt = {
  db: (v, d = 1) => (v <= -119 ? '−∞' : (v > 0 ? '+' : v < 0 ? '−' : '') + Math.abs(v).toFixed(d).replace('.', ',')) + ' dB',
  num: (v, d = 1) => (v < 0 ? '−' : '') + Math.abs(v).toFixed(d).replace('.', ','),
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
  const el = h('div', { class: 'gr', title: 'Redukce zisku' }, i);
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

export function modal(title, body, actions) {
  const close = () => wrap.remove();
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

export const NOTE = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'B', 'H'];
export const noteName = (midi) => NOTE[((Math.round(midi) % 12) + 12) % 12] + (Math.floor(Math.round(midi) / 12) - 1);

export const icon = (d, extra = '') => `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true" ${extra}>${d}</svg>`;
