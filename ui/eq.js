import { t } from './i18n.js';
import { h, fmt, fitCanvas } from './widgets.js';

// ---------------------------------------------------------------- EQ math (RBJ, same as core) --------------------------
const SR = 48000;
function coeffs(type, f, g, q) {
  const A = 10 ** (g / 40), w = (2 * Math.PI * f) / SR, c = Math.cos(w), s = Math.sin(w), al = s / (2 * q);
  let b0, b1, b2, a0, a1, a2;
  if (type === 'peak') { b0 = 1 + al * A; b1 = -2 * c; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * c; a2 = 1 - al / A; }
  else if (type === 'hp') { b0 = (1 + c) / 2; b1 = -(1 + c); b2 = (1 + c) / 2; a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; }
  else {
    const sq = 2 * Math.sqrt(A) * al, sign = type === 'low' ? 1 : -1;
    b0 = A * ((A + 1) - sign * (A - 1) * c + sq); b1 = sign * 2 * A * ((A - 1) - sign * (A + 1) * c); b2 = A * ((A + 1) - sign * (A - 1) * c - sq);
    a0 = (A + 1) + sign * (A - 1) * c + sq; a1 = -sign * 2 * ((A - 1) + sign * (A + 1) * c); a2 = (A + 1) + sign * (A - 1) * c - sq;
  }
  return [b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0];
}
function magDb([b0, b1, b2, a1, a2], f) {
  const w = (2 * Math.PI * f) / SR, c1 = Math.cos(w), s1 = Math.sin(w), c2 = Math.cos(2 * w), s2 = Math.sin(2 * w);
  const nr = b0 + b1 * c1 + b2 * c2, ni = -(b1 * s1 + b2 * s2), dr = 1 + a1 * c1 + a2 * c2, di = -(a1 * s1 + a2 * s2);
  return 10 * Math.log10((nr * nr + ni * ni) / (dr * dr + di * di));
}
export function eqResponse(eq, f) {
  if (!eq.on) return 0;
  let db = 0;
  if (eq.hpfHz > 0) db += magDb(coeffs('hp', eq.hpfHz, 0, Math.SQRT1_2), f);
  if (eq.lowShelf.gainDb) db += magDb(coeffs('low', eq.lowShelf.freq, eq.lowShelf.gainDb, Math.SQRT1_2), f);
  for (const b of eq.bands) if (b.on && b.gainDb) db += magDb(coeffs('peak', b.freq, b.gainDb, b.q), f);
  if (eq.highShelf.gainDb) db += magDb(coeffs('high', eq.highShelf.freq, eq.highShelf.gainDb, Math.SQRT1_2), f);
  return db;
}

// Visual EQ: drag points (frequency left/right, gain up/down), wheel changes the bandwidth, double-click resets a point.
// src = { get: () => eq object, edit: (fn) => void (fn mutates the eq object), on: (redraw) => void }
export function eqEditor(src) {
  const c = h('canvas', { tabindex: 0, 'aria-label': t('EQ křivka. Táhni body: vodorovně frekvence, svisle zisk, kolečkem šířka pásma.', 'EQ curve. Drag points: horizontally frequency, vertically gain, wheel for bandwidth.') });
  const box = h('div', { class: 'eqbox' }, c);
  const F0 = 20, F1 = 20000, G = 12;
  let drag = null, hover = -1;
  const xOf = (f, w) => (Math.log(f / F0) / Math.log(F1 / F0)) * w;
  const fOf = (x, w) => F0 * (F1 / F0) ** (x / w);
  const handles = () => {
    const e = src.get();
    const list = [{ k: 'hpf', f: Math.max(20, e.hpfHz || 20), g: 0 }, { k: 'low', f: e.lowShelf.freq, g: e.lowShelf.gainDb }];
    e.bands.forEach((b, i) => list.push({ k: i, f: b.freq, g: b.gainDb, off: !b.on }));
    list.push({ k: 'high', f: e.highShelf.freq, g: e.highShelf.gainDb });
    return list;
  };
  function draw() {
    if (!box.isConnected || box.offsetParent === null) return;
    const { ctx, w, h: H, dpr } = fitCanvas(c);
    const yOf = (g) => H / 2 - (g / G) * (H / 2 - 12 * dpr);
    ctx.clearRect(0, 0, w, H);
    ctx.lineWidth = dpr; ctx.font = `${11 * dpr}px Urbanist`; ctx.fillStyle = '#98a6cf';
    for (const f of [50, 100, 200, 500, 1000, 2000, 5000, 10000]) {
      const x = xOf(f, w); ctx.strokeStyle = '#d7e3fc'; ctx.beginPath(); ctx.moveTo(x, 0); ctx.lineTo(x, H); ctx.stroke();
      ctx.fillText(fmt.hz(f).replace(' ', ''), x + 4 * dpr, H - 6 * dpr);
    }
    for (const g of [-12, -6, 0, 6, 12]) { const y = yOf(g); ctx.strokeStyle = g ? '#d7e3fc' : '#b6ccfe'; ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(w, y); ctx.stroke(); }
    const eq = src.get();
    ctx.beginPath();
    for (let x = 0; x <= w; x += 2 * dpr) { const y = yOf(Math.max(-G - 3, Math.min(G + 3, eqResponse(eq, fOf(x, w))))); x ? ctx.lineTo(x, y) : ctx.moveTo(x, y); }
    ctx.lineTo(w, H); ctx.lineTo(0, H); ctx.closePath();
    const gr = ctx.createLinearGradient(0, 0, 0, H); gr.addColorStop(0, 'rgba(76,102,238,.22)'); gr.addColorStop(1, 'rgba(76,102,238,0)'); ctx.fillStyle = gr; ctx.fill();
    ctx.beginPath();
    for (let x = 0; x <= w; x += 2 * dpr) { const y = yOf(Math.max(-G - 3, Math.min(G + 3, eqResponse(eq, fOf(x, w))))); x ? ctx.lineTo(x, y) : ctx.moveTo(x, y); }
    ctx.strokeStyle = eq.on ? '#4c66ee' : '#98a6cf'; ctx.lineWidth = 2 * dpr; ctx.stroke();
    handles().forEach((p, i) => {
      const x = xOf(p.f, w), y = yOf(p.g), r = (i === hover || (drag && drag.i === i) ? 8 : 6) * dpr;
      ctx.fillStyle = p.off ? '#c1d3fe' : i === 0 ? '#1b2550' : '#4c66ee';
      ctx.strokeStyle = '#ffffff'; ctx.lineWidth = 2 * dpr;
      ctx.beginPath(); ctx.roundRect(x - r, y - r, 2 * r, 2 * r, 3 * dpr); ctx.fill(); ctx.stroke();
    });
  }
  const pick = (ev) => {
    const r = c.getBoundingClientRect(), x = ev.clientX - r.left, y = ev.clientY - r.top;
    let best = -1, bd = 14;
    handles().forEach((p, i) => {
      const hx = xOf(p.f, r.width), hy = r.height / 2 - (p.g / G) * (r.height / 2 - 12);
      const d = Math.hypot(hx - x, hy - y); if (d < bd) { bd = d; best = i; }
    });
    return { i: best, x, y, r };
  };
  const apply = (i, f, g, dq = 0) => src.edit((e) => {
    const hs = handles()[i];
    f = Math.round(Math.min(18000, Math.max(20, f))); g = Math.round(Math.max(-G, Math.min(G, g)) * 10) / 10;
    if (hs.k === 'hpf') e.hpfHz = f < 25 ? 0 : Math.min(300, f);
    else if (hs.k === 'low') { e.lowShelf.freq = Math.min(500, f); e.lowShelf.gainDb = g; }
    else if (hs.k === 'high') { e.highShelf.freq = Math.max(3000, f); e.highShelf.gainDb = g; }
    else { const b = e.bands[hs.k]; b.freq = f; b.gainDb = g; b.on = true; if (dq) b.q = Math.min(8, Math.max(0.3, b.q * (dq > 0 ? 0.9 : 1.1))); }
  });
  c.addEventListener('pointerdown', (ev) => { const p = pick(ev); if (p.i >= 0) { drag = p; c.setPointerCapture(ev.pointerId); } });
  c.addEventListener('pointermove', (ev) => {
    const p = pick(ev);
    if (!drag) { hover = p.i; c.style.cursor = p.i >= 0 ? 'grab' : 'crosshair'; draw(); return; }
    apply(drag.i, fOf(p.x, p.r.width), ((p.r.height / 2 - p.y) / (p.r.height / 2 - 12)) * G);
  });
  c.addEventListener('pointerup', () => { drag = null; });
  c.addEventListener('wheel', (ev) => { const p = pick(ev); const hs = handles()[p.i]; if (p.i >= 0 && typeof hs.k === 'number') { ev.preventDefault(); apply(p.i, hs.f, hs.g, ev.deltaY); } }, { passive: false });
  c.addEventListener('dblclick', (ev) => { const p = pick(ev); if (p.i > 0) apply(p.i, handles()[p.i].f, 0); });
  src.on(draw);
  new ResizeObserver(draw).observe(box);
  box.redraw = draw;
  return box;
}

