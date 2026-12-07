import { store, live } from './app.js';
import { h, fmt, fader, toggle, select, NOTE } from './widgets.js';
import { ico } from './icons.js';

const E = () => store.params.effects;
const ed = (fn) => store.edit((p) => fn(p.effects));

function card(title, sub, onKey, ...body) {
  const icn = { Autotune: ['music-2', 'var(--teal)'], 'Ladění a formant': ['audio-waveform', 'var(--violet)'], Harmonizér: ['layers-plus', 'var(--blue)'], Dozvuk: ['radio', 'var(--orange)'], 'Hlasové efekty': ['sparkles', 'var(--rose)'] }[title] || ['sparkles', 'var(--blue)'];
  const sw = onKey ? toggle({ label: title + ' zapnuto', checked: onKey(), onChange: (v) => ed((e) => { onKey(e, v); }) }) : null;
  const c = h('article', { class: 'card stack' }, h('div', { class: 'cardhead' }, h('div', { style: '--c:' + icn[1] }, h('span', { class: 'ic', style: 'margin-bottom:10px', html: ico(icn[0], 20) }), h('h2', {}, title), h('p', { class: 'muted', style: 'font-size:13px;margin-top:4px' }, sub)), sw), ...body);
  if (sw) store.on(() => { sw.set(onKey()); c.style.opacity = onKey() ? 1 : 0.7; });
  return c;
}
const fx = (label, get, set, min, max, step, format, def) => {
  const el = fader({ label, min, max, step, value: get(), def: def ?? get(), format, onInput: (v) => ed((e) => set(e, v)) });
  store.on(() => { if (document.activeElement !== el.querySelector('input')) el.setValue(get()); });
  return el;
};

export default {
  mount(el) {
    // --- autotune with live note display
    const big = h('div', { class: 'notebig', 'aria-live': 'off' }, '—');
    const needle = h('i');
    const cents = h('span', { class: 'num muted' }, '');
    live.subs.pitch.add((p) => {
      if (el.offsetParent === null) return;
      big.textContent = p.midi ? p.noteCs : '–'; big.classList.toggle('idle', !p.midi);
      needle.style.left = 50 + Math.max(-50, Math.min(50, p.cents)) + '%';
      needle.classList.toggle('in', Math.abs(p.cents) < 15 && !!p.midi);
      cents.textContent = p.midi ? (p.cents >= 0 ? '+' : '−') + Math.abs(Math.round(p.cents)) + ' centů' : 'žádný tón';
    });
    const at = E().autotune;
    const key = select(NOTE.map((n, i) => [String(i), n]), String(at.key), (v) => ed((e) => { e.autotune.key = +v; }), 'Tónina');
    const scale = select([['1', 'Dur'], ['2', 'Moll'], ['0', 'Chromaticky']], String(at.scale), (v) => ed((e) => { e.autotune.scale = +v; }), 'Stupnice');
    store.on(() => { key.value = String(E().autotune.key); scale.value = String(E().autotune.scale); });
    const autotune = card('Autotune', 'Dotáhne tón k nejbližší notě ve stupnici. Rychlost 0 ms = robotický efekt.', (e, v) => (e ? (e.autotune.on = v) : E().autotune.on),
      h('div', { class: 'row' }, big, h('div', { style: 'flex:1;display:grid;gap:6px' }, h('div', { class: 'cents', 'aria-hidden': 'true' }, needle), cents)),
      h('div', { class: 'row' }, h('label', { class: 'field' }, 'Tónina', key), h('label', { class: 'field' }, 'Stupnice', scale)),
      fx('Rychlost dotažení', () => E().autotune.retuneMs, (e, v) => (e.autotune.retuneMs = v), 0, 400, 1, fmt.ms, 40),
      fx('Síla', () => E().autotune.amount, (e, v) => (e.autotune.amount = v), 0, 1, 0.01, fmt.pct, 1),
      fx('Lidskost', () => E().autotune.humanize, (e, v) => (e.autotune.humanize = v), 0, 1, 0.01, fmt.pct, 0.2));

    const pitch = card('Ladění a formant', 'Posun výšky hlasu. Formant mění „velikost“ hlasu nezávisle na výšce.', (e, v) => (e ? (e.pitch.on = v) : E().pitch.on),
      fx('Výška', () => E().pitch.semitones, (e, v) => (e.pitch.semitones = v), -12, 12, 0.1, (v) => fmt.num(v) + ' půltónů', 0),
      fx('Formant', () => E().pitch.formantSemitones, (e, v) => (e.pitch.formantSemitones = v), -12, 12, 0.1, (v) => fmt.num(v) + ' půltónů', 0),
      h('label', { class: 'row muted' }, toggle({ label: 'Zachovat formant', checked: E().pitch.preserveFormant, onChange: (v) => ed((e) => { e.pitch.preserveFormant = v; }) }), 'Zachovat přirozenou barvu hlasu'));

    const voice = (i) => h('div', { class: 'stack card', style: 'background:var(--surf2)' },
      h('div', { class: 'row between' }, h('b', {}, 'Hlas ' + (i + 1)), toggle({ label: 'Hlas ' + (i + 1) + ' zapnut', checked: E().harmonizer.voices[i].on, onChange: (v) => ed((e) => { e.harmonizer.voices[i].on = v; }) })),
      fx('Interval (stupně)', () => E().harmonizer.voices[i].interval, (e, v) => (e.harmonizer.voices[i].interval = Math.round(v)), -7, 7, 1, (v) => (v > 0 ? '+' : v < 0 ? '−' : '') + Math.abs(Math.round(v)), 2),
      fx('Hlasitost', () => E().harmonizer.voices[i].gainDb, (e, v) => (e.harmonizer.voices[i].gainDb = v), -24, 0, 0.5, fmt.db, -6));
    const harm = card('Harmonizér', 'Přidá druhé hlasy podle tóniny z Autotune (třeba +2 = tercie).', (e, v) => (e ? (e.harmonizer.on = v) : E().harmonizer.on),
      h('div', { class: 'grid', style: 'grid-template-columns:repeat(auto-fit,minmax(200px,1fr))' }, voice(0), voice(1)));

    const rtype = select([['0', 'Pokoj'], ['1', 'Sál'], ['2', 'Plate']], String(E().reverb.type), (v) => ed((e) => { e.reverb.type = +v; }), 'Typ dozvuku');
    store.on(() => { rtype.value = String(E().reverb.type); });
    const reverb = card('Dozvuk', 'Prostor kolem hlasu. Na zpěv plate kolem 15 %, na mluvení raději vypnout.', (e, v) => (e ? (e.reverb.on = v) : E().reverb.on),
      h('label', { class: 'field' }, 'Typ', rtype),
      fx('Délka', () => E().reverb.sizeS, (e, v) => (e.reverb.sizeS = v), 0.2, 6, 0.05, (v) => fmt.num(v, 2) + ' s', 1.4),
      fx('Tlumení výšek', () => E().reverb.damping, (e, v) => (e.reverb.damping = v), 0, 1, 0.01, fmt.pct, 0.5),
      fx('Předzpoždění', () => E().reverb.preDelayMs, (e, v) => (e.reverb.preDelayMs = v), 0, 150, 1, fmt.ms, 20),
      fx('Mix', () => E().reverb.mix, (e, v) => (e.reverb.mix = v), 0, 1, 0.01, fmt.pct, 0.15));

    const TYPES = ['Žádný', 'Robot', 'Rádio', 'Telefon', 'Megafon', 'Bitcrush', 'Démon'];
    const vbtns = TYPES.map((t, i) => h('button', { type: 'button', 'aria-pressed': String(E().voiceFx.type === i), onclick: () => ed((e) => { e.voiceFx.type = i; }) }, t));
    store.on(() => vbtns.forEach((b, i) => b.setAttribute('aria-pressed', String(E().voiceFx.type === i))));
    const vfx = card('Hlasové efekty', 'Jedním klikem jiný charakter hlasu. Slyší ho všichni ve vysílání.', null,
      h('div', { class: 'vfx', role: 'group', 'aria-label': 'Hlasový efekt' }, ...vbtns),
      fx('Mix', () => E().voiceFx.amount, (e, v) => (e.voiceFx.amount = v), 0, 1, 0.01, fmt.pct, 1));

    el.append(h('div', { class: 'head' }, h('div', {}, h('h1', {}, 'Efekty'), h('p', {}, 'Efekty běží na cestě do vysílání. Ladicí efekty přidají asi 25 ms zpoždění, jen když jsou zapnuté. Chceš je slyšet? V Nastavení přepni odposlech na „Jak tě slyší ostatní“.'))),
      h('div', { class: 'fxgrid' }, autotune, harm, pitch, vfx, reverb));
  },
};
