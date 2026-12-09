import { store, live, navigate, hearEffects } from './app.js';
import { h, fmt, fader, toggle, select, NOTE } from './widgets.js';
import { t } from './i18n.js';
import { ico } from './icons.js';

const E = () => store.params.effects;
// Effects only reach your ears with the monitor on "How others hear you", so switching one on moves the monitor there.
const ed = (fn) => { store.edit((p) => fn(p.effects)); hearEffects(); };

// Ready-made "models": one click sets the detailed sliders below.
const AT_MODELS = [
  ['natural', t('Přirozený', 'Natural'), (a) => { a.on = true; a.retuneMs = 35; a.amount = 0.95; a.humanize = 0.3; }],
  ['pop', 'Pop', (a) => { a.on = true; a.retuneMs = 12; a.amount = 1; a.humanize = 0.1; }],
  ['hard', t('Tvrdý (T-Pain)', 'Hard (T-Pain)'), (a) => { a.on = true; a.retuneMs = 0; a.amount = 1; a.humanize = 0; }],
  ['subtle', t('Jemná korekce', 'Subtle fix'), (a) => { a.on = true; a.retuneMs = 80; a.amount = 0.8; a.humanize = 0.5; }],
];
const HARM_MODELS = [
  ['third', t('Tercie', 'Third'), (h) => { h.on = true; h.voices[0] = { on: true, interval: 2, gainDb: -6 }; h.voices[1].on = false; }],
  ['fifth', t('Kvinta', 'Fifth'), (h) => { h.on = true; h.voices[0] = { on: true, interval: 4, gainDb: -7 }; h.voices[1].on = false; }],
  ['octave', t('Oktáva dolů', 'Octave down'), (h) => { h.on = true; h.voices[0] = { on: true, interval: -7, gainDb: -8 }; h.voices[1].on = false; }],
  ['choir', t('Sbor', 'Choir'), (h) => { h.on = true; h.voices[0] = { on: true, interval: 2, gainDb: -8 }; h.voices[1] = { on: true, interval: 4, gainDb: -9 }; }],
];
function model(list, pick, label) {
  return h('div', { class: 'field' }, h('span', {}, label),
    h('div', { class: 'row', style: 'gap:6px' }, ...list.map(([, name, apply]) => h('button', { class: 'btn small', onclick: () => ed((e) => { apply(pick(e)); if (pick === pickHarm) e.autotune.on = true; }) }, name))));
}
const pickHarm = (e) => e.harmonizer;

function card([title, ...icn], sub, onKey, ...body) {
  const sw = onKey ? toggle({ label: title + t(' zapnuto', ' on'), checked: onKey(), onChange: (v) => ed((e) => { onKey(e, v); }) }) : null;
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
      cents.textContent = p.midi ? (p.cents >= 0 ? '+' : '−') + Math.abs(Math.round(p.cents)) + t(' centů', ' cents') : t('žádný tón', 'no note');
    });
    const at = E().autotune;
    const key = select(NOTE.map((n, i) => [String(i), n]), String(at.key), (v) => ed((e) => { e.autotune.key = +v; }), t('Tónina', 'Key'));
    const scale = select([['1', t('Dur', 'Major')], ['2', t('Moll', 'Minor')], ['0', t('Chromaticky', 'Chromatic')]], String(at.scale), (v) => ed((e) => { e.autotune.scale = +v; }), t('Stupnice', 'Scale'));
    const notes = h('p', { class: 'note', 'aria-live': 'polite' });
    const paintNotes = () => {
      const a = E().autotune, iv = a.scale === 1 ? [0, 2, 4, 5, 7, 9, 11] : a.scale === 2 ? [0, 2, 3, 5, 7, 8, 10] : null;
      notes.textContent = iv ? t('Povolené tóny: ', 'Allowed notes: ') + iv.map((i) => NOTE[(a.key + i) % 12]).join(' ') + t('. Zpívej v této tónině, jinak tě to „natáhne“ jinam.', '. Sing in this key, otherwise it pulls you to the wrong note.')
        : t('Chromaticky: povolené jsou všechny půltóny, tón se dotáhne jen k nejbližšímu.', 'Chromatic: every semitone is allowed, a note is only pulled to the nearest one.');
    };
    store.on(() => { key.value = String(E().autotune.key); scale.value = String(E().autotune.scale); paintNotes(); });
    const autotune = card(['Autotune', 'music-2', 'var(--teal)'], t('Dotáhne tón k nejbližší notě ve stupnici. Rychlost 0 ms = robotický efekt.', 'Pulls each note to the nearest one in the scale. Speed 0 ms = the robotic effect.'), (e, v) => (e ? (e.autotune.on = v) : E().autotune.on),
      h('div', { class: 'row' }, big, h('div', { style: 'flex:1;display:grid;gap:6px' }, h('div', { class: 'cents', 'aria-hidden': 'true' }, needle), cents)),
      model(AT_MODELS, (e) => e.autotune, t('Model', 'Model')),
      h('div', { class: 'row' }, h('label', { class: 'field' }, t('Tónina', 'Key'), key), h('label', { class: 'field' }, t('Stupnice', 'Scale'), scale)), notes,
      fx(t('Rychlost dotažení', 'Retune speed'), () => E().autotune.retuneMs, (e, v) => (e.autotune.retuneMs = v), 0, 400, 1, fmt.ms, 40),
      fx(t('Síla', 'Amount'), () => E().autotune.amount, (e, v) => (e.autotune.amount = v), 0, 1, 0.01, fmt.pct, 1),
      fx(t('Lidskost', 'Humanize'), () => E().autotune.humanize, (e, v) => (e.autotune.humanize = v), 0, 1, 0.01, fmt.pct, 0.2));

    const pitch = card([t('Ladění a formant', 'Pitch and formant'), 'audio-waveform', 'var(--violet)'], t('Posun výšky hlasu. Formant mění „velikost“ hlasu nezávisle na výšce.', 'Shifts your pitch. The formant changes the "size" of the voice independently of pitch.'), (e, v) => (e ? (e.pitch.on = v) : E().pitch.on),
      fx(t('Výška', 'Pitch'), () => E().pitch.semitones, (e, v) => (e.pitch.semitones = v), -12, 12, 0.1, (v) => fmt.num(v) + t(' půltónů', ' semitones'), 0),
      fx(t('Formant', 'Formant'), () => E().pitch.formantSemitones, (e, v) => (e.pitch.formantSemitones = v), -12, 12, 0.1, (v) => fmt.num(v) + t(' půltónů', ' semitones'), 0),
      h('label', { class: 'row muted' }, toggle({ label: t('Zachovat formant', 'Keep formant'), checked: E().pitch.preserveFormant, onChange: (v) => ed((e) => { e.pitch.preserveFormant = v; }) }), t('Zachovat přirozenou barvu hlasu', 'Keep your natural voice colour')));

    const voice = (i) => h('div', { class: 'stack card', style: 'background:var(--surf2)' },
      h('div', { class: 'row between' }, h('b', {}, t('Hlas ', 'Voice ') + (i + 1)), toggle({ label: t('Hlas ', 'Voice ') + (i + 1) + t(' zapnut', ' on'), checked: E().harmonizer.voices[i].on, onChange: (v) => ed((e) => { e.harmonizer.voices[i].on = v; }) })),
      fx(t('Interval (stupně)', 'Interval (steps)'), () => E().harmonizer.voices[i].interval, (e, v) => (e.harmonizer.voices[i].interval = Math.round(v)), -7, 7, 1, (v) => (v > 0 ? '+' : v < 0 ? '−' : '') + Math.abs(Math.round(v)), 2),
      fx(t('Hlasitost', 'Volume'), () => E().harmonizer.voices[i].gainDb, (e, v) => (e.harmonizer.voices[i].gainDb = v), -24, 0, 0.5, fmt.db, -6));
    const harm = card([t('Harmonizér', 'Harmonizer'), 'layers-plus', 'var(--blue)'], t('Přidá druhé hlasy podle tóniny z Autotune (třeba +2 = tercie).', 'Adds backing voices in the Autotune key (+2 = a third).'), (e, v) => (e ? (e.harmonizer.on = v) : E().harmonizer.on),
      model(HARM_MODELS, pickHarm, t('Styl', 'Style')),
      h('div', { class: 'grid', style: 'grid-template-columns:repeat(auto-fit,minmax(200px,1fr))' }, voice(0), voice(1)));

    const rtype = select([['0', t('Pokoj', 'Room')], ['1', t('Sál', 'Hall')], ['2', 'Plate']], String(E().reverb.type), (v) => ed((e) => { e.reverb.type = +v; }), t('Typ dozvuku', 'Reverb type'));
    store.on(() => { rtype.value = String(E().reverb.type); });
    const reverb = card([t('Dozvuk', 'Reverb'), 'radio', 'var(--orange)'], t('Prostor kolem hlasu. Na zpěv plate kolem 15 %, na mluvení raději vypnout.', 'Space around the voice. For singing a plate around 15 %, for talking better off.'), (e, v) => (e ? (e.reverb.on = v) : E().reverb.on),
      h('label', { class: 'field' }, t('Typ', 'Type'), rtype),
      fx(t('Délka', 'Length'), () => E().reverb.sizeS, (e, v) => (e.reverb.sizeS = v), 0.2, 6, 0.05, (v) => fmt.num(v, 2) + ' s', 1.4),
      fx(t('Tlumení výšek', 'High damping'), () => E().reverb.damping, (e, v) => (e.reverb.damping = v), 0, 1, 0.01, fmt.pct, 0.5),
      fx(t('Předzpoždění', 'Pre-delay'), () => E().reverb.preDelayMs, (e, v) => (e.reverb.preDelayMs = v), 0, 150, 1, fmt.ms, 25),
      fx('Mix', () => E().reverb.mix, (e, v) => (e.reverb.mix = v), 0, 1, 0.01, fmt.pct, 0.15));

    const vfx = h('article', { class: 'card stack', style: '--c:var(--rose)' }, h('span', { class: 'ic', html: ico('venus', 20) }), h('h2', {}, t('Změna hlasu', 'Voice changer')),
      h('p', { class: 'muted', style: 'font-size:13px' }, t('Dívka, hluboký hlas, robot, démon a další mají vlastní sekci s obrázky.', 'Girl, deep voice, robot, demon and more live in their own section with pictures.')),
      h('button', { class: 'btn primary', style: 'justify-self:start', onclick: () => navigate('hlasy') }, t('Otevřít změnu hlasu', 'Open the voice changer')));
    el.append(h('div', { class: 'head' }, h('div', {}, h('h1', {}, t('Efekty', 'Effects')), h('p', {}, t('Efekty běží na cestě do vysílání. Ladicí efekty přidají asi 25 ms zpoždění, jen když jsou zapnuté. Chceš je slyšet? V Nastavení přepni odposlech na „Jak tě slyší ostatní“.', 'Effects run on the way to the broadcast. Pitch effects add about 25 ms of delay, only while on. Want to hear them? Set the monitor to "How others hear you" in Settings.')))),
      h('div', { class: 'fxgrid' }, autotune, harm, pitch, vfx, reverb));
  },
};
