import { store, call, live, navigate } from './app.js';
import { h, fmt, fader, toggle, meter, grMeter, fitCanvas, modal, toast, noteName } from './widgets.js';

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
function eqResponse(eq, f) {
  if (!eq.on) return 0;
  let db = 0;
  if (eq.hpfHz > 0) db += magDb(coeffs('hp', eq.hpfHz, 0, Math.SQRT1_2), f);
  if (eq.lowShelf.gainDb) db += magDb(coeffs('low', eq.lowShelf.freq, eq.lowShelf.gainDb, Math.SQRT1_2), f);
  for (const b of eq.bands) if (b.on && b.gainDb) db += magDb(coeffs('peak', b.freq, b.gainDb, b.q), f);
  if (eq.highShelf.gainDb) db += magDb(coeffs('high', eq.highShelf.freq, eq.highShelf.gainDb, Math.SQRT1_2), f);
  return db;
}

function eqEditor() {
  const c = h('canvas', { tabindex: 0, 'aria-label': 'EQ křivka. Táhni body: vodorovně frekvence, svisle zisk, kolečkem šířka pásma.' });
  const box = h('div', { class: 'eqbox' }, c);
  const F0 = 20, F1 = 20000, G = 12;
  let drag = null, hover = -1;
  const xOf = (f, w) => (Math.log(f / F0) / Math.log(F1 / F0)) * w;
  const fOf = (x, w) => F0 * (F1 / F0) ** (x / w);
  const handles = () => {
    const e = store.params.eq;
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
    ctx.lineWidth = dpr; ctx.font = `${11 * dpr}px Inter`; ctx.fillStyle = '#77748f';
    for (const f of [50, 100, 200, 500, 1000, 2000, 5000, 10000]) {
      const x = xOf(f, w); ctx.strokeStyle = '#211f33'; ctx.beginPath(); ctx.moveTo(x, 0); ctx.lineTo(x, H); ctx.stroke();
      ctx.fillText(fmt.hz(f).replace(' ', ''), x + 4 * dpr, H - 6 * dpr);
    }
    for (const g of [-12, -6, 0, 6, 12]) { const y = yOf(g); ctx.strokeStyle = g ? '#211f33' : '#3b3856'; ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(w, y); ctx.stroke(); }
    const eq = store.params.eq;
    ctx.beginPath();
    for (let x = 0; x <= w; x += 2 * dpr) { const y = yOf(Math.max(-G - 3, Math.min(G + 3, eqResponse(eq, fOf(x, w))))); x ? ctx.lineTo(x, y) : ctx.moveTo(x, y); }
    ctx.lineTo(w, H); ctx.lineTo(0, H); ctx.closePath();
    ctx.fillStyle = 'rgba(111,227,208,.10)'; ctx.fill();
    ctx.beginPath();
    for (let x = 0; x <= w; x += 2 * dpr) { const y = yOf(Math.max(-G - 3, Math.min(G + 3, eqResponse(eq, fOf(x, w))))); x ? ctx.lineTo(x, y) : ctx.moveTo(x, y); }
    ctx.strokeStyle = eq.on ? '#6fe3d0' : '#5f5c7a'; ctx.lineWidth = 2 * dpr; ctx.stroke();
    handles().forEach((p, i) => {
      const x = xOf(p.f, w), y = yOf(p.g), r = (i === hover || (drag && drag.i === i) ? 8 : 6) * dpr;
      ctx.fillStyle = p.off ? '#3b3856' : i === 0 ? '#eeeaf8' : '#b9a4ff';
      ctx.strokeStyle = '#13121f'; ctx.lineWidth = 2 * dpr;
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
  const apply = (i, f, g, dq = 0) => store.edit((p) => {
    const e = p.eq, hs = handles()[i];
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
  store.on(draw);
  new ResizeObserver(draw).observe(box);
  box.redraw = draw;
  return box;
}

// ---------------------------------------------------------------- blocks -----------------------------------------------
// Each block: key in params (for .on), title, main fader, detail faders, live info.
const B = (title, key, main, detail = [], info) => ({ title, key, main, detail, info });
const F = (label, path, min, max, step, format, log) => ({ label, path, min, max, step, format, log });
const BLOCKS = [
  B('Vstup', null, F('Zesílení', 'input.gainDb', -24, 24, 0.5, fmt.db), [], (m) => ['meter', m.inputPeakDb]),
  B('Gate', 'gate', F('Práh', 'gate.thresholdDb', -80, -20, 0.5, fmt.db), [F('Útlum', 'gate.rangeDb', 0, 60, 1, (v) => fmt.db(-v)), F('Náběh', 'gate.attackMs', 0.1, 50, 0.1, fmt.ms, true), F('Držení', 'gate.holdMs', 0, 500, 5, fmt.ms), F('Doznění', 'gate.releaseMs', 10, 1000, 5, fmt.ms, true)], (m) => ['led', m.gateOpen, m.gateOpen ? 'Otevřeno' : 'Zavřeno']),
  B('Odšumění', 'denoise', F('Síla', 'denoise.amount', 0, 1, 0.01, fmt.pct), [F('Potlačení stálého šumu', 'denoise.spectralReductionDb', 0, 30, 0.5, fmt.db)], (m) => ['text', 'Hlas ' + Math.round(m.denoiseVad * 100) + ' %']),
  B('De-plosive', 'deplosive', F('Citlivost (práh)', 'deplosive.thresholdDb', -50, -10, 0.5, fmt.db)),
  B('Ekvalizér', 'eq', F('Dolní propust (HPF)', 'eq.hpfHz', 20, 300, 1, (v) => (v < 25 ? 'Vyp.' : fmt.hz(v)), true), 'eq'),
  B('De-esser', 'deesser', F('Práh', 'deesser.thresholdDb', -60, 0, 0.5, fmt.db), [F('Frekvence', 'deesser.freqHz', 3000, 10000, 10, fmt.hz, true), F('Max. útlum', 'deesser.maxReductionDb', 0, 20, 0.5, fmt.db)], (m) => ['gr', m.deesserReductionDb, 12]),
  B('Kompresor', 'comp', F('Práh', 'comp.thresholdDb', -60, 0, 0.5, fmt.db), [F('Poměr', 'comp.ratio', 1, 20, 0.1, (v) => fmt.num(v) + ' : 1', true), F('Koleno', 'comp.kneeDb', 0, 24, 0.5, fmt.db), F('Náběh', 'comp.attackMs', 0.1, 100, 0.1, fmt.ms, true), F('Doznění', 'comp.releaseMs', 10, 1000, 5, fmt.ms, true), F('Doplnění zisku', 'comp.makeupDb', 0, 24, 0.5, fmt.db)], (m) => ['gr', m.compGainReductionDb, 15]),
  B('Saturace', 'saturation', F('Buzení', 'saturation.driveDb', 0, 24, 0.5, fmt.db), [F('Mix', 'saturation.mix', 0, 1, 0.01, fmt.pct)]),
  B('Efekty', 'fx', null),
  B('Limiter', 'limiter', F('Strop', 'limiter.ceilingDb', -12, 0, 0.1, fmt.db), [F('Doznění', 'limiter.releaseMs', 1, 500, 1, fmt.ms, true)], (m) => ['gr', m.limiterReductionDb, 6]),
  B('Výstup', null, F('Hlasitost', 'output.gainDb', -24, 0, 0.5, fmt.db), [], (m) => ['text', fmt.num(m.outputShortTermLufs, 1) + ' LUFS']),
];
const get = (path) => path.split('.').reduce((o, k) => o[k], store.params);
const setPath = (path, v) => store.edit((p) => { const ks = path.split('.'); const last = ks.pop(); ks.reduce((o, k) => o[k], p)[last] = v; });

function fxSummary() {
  const e = store.params.effects, on = [];
  if (e.autotune.on) on.push('Autotune'); if (e.pitch.on) on.push('Ladění'); if (e.harmonizer.on) on.push('Harmonizér');
  if (e.voiceFx.type) on.push(['', 'Robot', 'Rádio', 'Telefon', 'Megafon', 'Bitcrush', 'Démon'][e.voiceFx.type]); if (e.reverb.on) on.push('Dozvuk');
  return on.length ? on.join(' · ') : 'Žádné efekty';
}

function blockCard(b, idx) {
  const card = h('article', { class: 'blk' });
  const faders = [];
  const mk = (f, big) => { const el = fader({ label: f.label, min: f.min, max: f.max, step: f.step, value: get(f.path), format: f.format, log: f.log, big, onInput: (v) => setPath(f.path, v) }); faders.push([el, f]); return el; };
  const sw = b.key && b.key !== 'fx' ? toggle({ label: b.title + ' zapnuto', checked: store.params[b.key].on, onChange: (v) => setPath(b.key + '.on', v) }) : null;
  const info = h('div', { class: 'info' });
  let infoKind = null;
  card.append(h('div', { class: 't' }, h('span', { class: 'n' }, String(idx + 1).padStart(2, '0')), h('h3', {}, b.title), sw));
  if (b.key === 'fx') {
    const sum = h('p', { class: 'muted', style: 'font-size:13px;min-height:40px' }, fxSummary());
    card.append(sum, h('button', { class: 'btn small more', onclick: () => navigate('efekty') }, 'Otevřít efekty'));
    store.on(() => { sum.textContent = fxSummary(); });
    return card;
  }
  card.append(mk(b.main, true), info);
  if (b.info) {
    const probe = b.info(live.meters || { inputPeakDb: -120, gateOpen: false, denoiseVad: 0, deesserReductionDb: 0, compGainReductionDb: 0, limiterReductionDb: 0, outputShortTermLufs: -70 });
    infoKind = probe[0];
    const w = infoKind === 'meter' ? meter() : infoKind === 'gr' ? grMeter(probe[2]) : infoKind === 'led' ? h('i', { class: 'led' }) : null;
    const tx = h('span', { class: 'num' });
    if (w) info.append(w); info.append(tx);
    live.subs.meters.add((m) => {
      if (card.offsetParent === null) return;
      const [k, v, extra] = b.info(m);
      if (k === 'meter') { w.set(v); tx.textContent = fmt.db(v); }
      else if (k === 'gr') { w.set(v); tx.textContent = v > 0.05 ? '−' + fmt.num(v) + ' dB' : '—'; }
      else if (k === 'led') { w.classList.toggle('on', v); tx.textContent = extra; }
      else tx.textContent = v;
    });
  }
  let detail = null;
  if (b.detail === 'eq' || b.detail.length) {
    const more = h('button', { class: 'btn ghost small more', 'aria-expanded': 'false' }, 'Detail');
    more.onclick = () => {
      const open = !card.classList.contains('open');
      card.classList.toggle('open', open); more.setAttribute('aria-expanded', String(open)); more.textContent = open ? 'Skrýt detail' : 'Detail';
      if (open && !detail) {
        detail = h('div', { class: 'detail' });
        if (b.detail === 'eq') {
          const ed = eqEditor();
          detail.append(ed, h('p', { class: 'note', style: 'grid-column:1/-1' }, 'Táhni body: vodorovně frekvence, svisle zisk. Kolečko myši mění šířku pásma, dvojklik vynuluje.'));
          detail.append(mk(F('Nízké (shelf)', 'eq.lowShelf.gainDb', -12, 12, 0.5, fmt.db)), mk(F('Vysoké (shelf)', 'eq.highShelf.gainDb', -12, 12, 0.5, fmt.db)));
          requestAnimationFrame(ed.redraw);
        } else b.detail.forEach((f) => detail.append(mk(f)));
        card.append(detail);
      }
      if (detail) detail.hidden = !open;
    };
    card.append(more);
  }
  store.on(() => {
    faders.forEach(([el, f]) => { if (document.activeElement !== el.querySelector('input')) el.setValue(get(f.path)); });
    if (sw) { sw.set(store.params[b.key].on); card.classList.toggle('off', !store.params[b.key].on); }
  });
  return card;
}

// ---------------------------------------------------------------- voice print (hero) -----------------------------------
// Signature visual: raw voice (lilac) vs processed voice (mint) as mirrored level ribbons, pitch as a fine line above.
function voicePrint() {
  const c = h('canvas', { 'aria-hidden': 'true' });
  const note = h('b', {}, '–'), lufs = h('b', { class: 'num' }, '–');
  const key = (col, t) => h('span', { class: 'k' }, h('i', { style: 'background:' + col }), t);
  const box = h('div', { class: 'print' }, c, h('div', { class: 'cap' }, h('h3', { style: 'color:var(--ink);font-size:15px' }, 'Otisk hlasu'),
    key('#b9a4ff', 'Syrový mikrofon'), key('#6fe3d0', 'Po úpravě'), h('span', { style: 'margin-left:auto' }, 'Tón ', note), h('span', {}, lufs)));
  const N = 420, hist = [];
  let last = { midi: 0 };
  live.subs.pitch.add((p) => { last = p; note.textContent = p.midi ? p.noteCs || noteName(p.midi) : '–'; });
  live.subs.meters.add((m) => {
    hist.push({ midi: last.midi, inL: m.inputPeakDb, outL: m.broadcastPeakDb, hot: m.broadcastPeakDb > -1 });
    if (hist.length > N) hist.shift();
    lufs.textContent = m.outputShortTermLufs > -69 ? fmt.num(m.outputShortTermLufs, 1) + ' LUFS' : '– LUFS';
  });
  (function frame() {
    requestAnimationFrame(frame);
    if (box.offsetParent === null) return;
    const { ctx, w, h: H, dpr } = fitCanvas(c);
    ctx.clearRect(0, 0, w, H);
    const mid = H * 0.66, amp = H * 0.26, dx = w / N, lv = (db) => Math.max(0, Math.min(1, (db + 60) / 60));
    const ribbon = (key, col, sign) => {
      ctx.beginPath(); ctx.moveTo(w - hist.length * dx, mid);
      hist.forEach((s, i) => ctx.lineTo(w - (hist.length - i) * dx, mid + sign * lv(s[key]) * amp));
      ctx.lineTo(w, mid); ctx.closePath(); ctx.fillStyle = col; ctx.fill();
    };
    ribbon('inL', 'rgba(185,164,255,.32)', 1);
    ribbon('outL', 'rgba(111,227,208,.55)', -1);
    ctx.fillStyle = 'rgba(238,234,248,.12)'; ctx.fillRect(0, mid, w, dpr);
    hist.forEach((s, i) => { if (s.hot) { ctx.fillStyle = '#ff5a4a'; ctx.fillRect(w - (hist.length - i) * dx, mid - amp - 4 * dpr, Math.ceil(dx), 3 * dpr); } });
    // pitch line in the top band
    const top = 44 * dpr, bot = mid - amp - 10 * dpr, yOf = (m) => bot - ((m - 40) / 40) * (bot - top);
    ctx.lineWidth = 2 * dpr; ctx.lineCap = 'round'; ctx.strokeStyle = 'rgba(238,234,248,.85)';
    ctx.beginPath(); let pen = false;
    hist.forEach((s, i) => { const x = w - (hist.length - i) * dx; if (!s.midi) { pen = false; return; } const y = yOf(Math.max(40, Math.min(80, s.midi))); pen ? ctx.lineTo(x, y) : ctx.moveTo(x, y); pen = true; });
    ctx.stroke();
  })();
  return box;
}

function sidePanel() {
  const st = (k, label) => { const b = h('b', { class: 'num' }, '—'); return [h('div', { class: 'stat' }, b, h('span', {}, label)), b, k]; };
  const items = [st('lufs', 'Hlasitost (LUFS)'), st('gr', 'Komprese'), st('cpu', 'Procesor')];
  live.subs.meters.add((m) => {
    items[0][1].textContent = m.outputShortTermLufs > -69 ? fmt.num(m.outputShortTermLufs, 1) : '—';
    items[1][1].textContent = m.compGainReductionDb > 0.1 ? '−' + fmt.num(m.compGainReductionDb) + ' dB' : '0 dB';
    items[2][1].textContent = Math.round(m.cpuPercent) + ' %';
  });
  const dirty = h('p', { class: 'note' }, '');
  store.on(() => { dirty.textContent = store.state.dirty ? 'Máš neuložené změny v profilu „' + store.state.profile.name + '“.' : 'Profil „' + store.state.profile.name + '“ je uložený.'; });
  const save = h('button', { class: 'btn', onclick: async () => { const r = await call('profiles.save'); if (r.ok) { store.state.dirty = false; store.setState(store.state); toast('info', 'Profil uložen.'); } } }, 'Uložit profil');
  const saveAs = h('button', { class: 'btn ghost', onclick: () => {
    const inp = h('input', { class: 'input', value: store.state.profile.name + ' 2', 'aria-label': 'Název profilu' });
    modal('Uložit jako nový profil', h('label', { class: 'field' }, 'Název', inp), [['Zrušit', 'ghost'], ['Uložit', 'primary', async () => {
      if (!inp.value.trim()) return false;
      const r = await call('profiles.saveAs', { name: inp.value.trim(), kind: store.state.profile.kind });
      if (r.ok) await store.refresh();
    }]]);
  } }, 'Uložit jako…');
  return h('div', { class: 'card macro' },
    h('div', { class: 'stats', style: 'grid-template-columns:repeat(3,minmax(0,1fr))' }, ...items.map((i) => i[0])),
    h('button', { class: 'btn primary', onclick: () => navigate('asistent') }, 'Spustit Asistenta'),
    h('div', { class: 'row' }, save, saveAs), dirty);
}

export default {
  mount(el) {
    el.append(
      h('div', { class: 'head' }, h('div', {}, h('h1', {}, 'Studio'), h('p', {}, 'Celý řetězec, kterým tvůj hlas prochází. Každý blok má hlavní ovladač, detail a živý měřák. Dvojklik na posuvník vrátí výchozí hodnotu.'))),
      h('div', { class: 'hero' }, voicePrint(), sidePanel()),
      h('div', { class: 'chain' }, ...BLOCKS.map(blockCard)));
  },
};
