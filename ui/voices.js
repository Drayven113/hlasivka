import { store } from './app.js';
import { h, fmt, fader } from './widgets.js';
import { ico } from './icons.js';
import { t } from './i18n.js';

// Voice changer: one-click characters built from the engine's pitch/formant shifter and voice effects.
// Each preset first resets the voice-changer fields, so presets never stack by accident.
const reset = (e) => {
  e.pitch.on = false; e.pitch.semitones = 0; e.pitch.formantSemitones = 0; e.pitch.preserveFormant = true;
  e.voiceFx.type = 0; e.voiceFx.amount = 0.8;
};
const shift = (st, fm, preserve = true) => (e) => { reset(e); e.pitch.on = true; e.pitch.semitones = st; e.pitch.formantSemitones = fm; e.pitch.preserveFormant = preserve; };
const vfx = (type, amount = 0.8, st = 0, fm = 0) => (e) => { reset(e); e.voiceFx.type = type; e.voiceFx.amount = amount; if (st || fm) { e.pitch.on = true; e.pitch.semitones = st; e.pitch.formantSemitones = fm; } };

export const PRESETS = [
  { id: 'off', name: t('Můj hlas', 'My voice'), sub: t('Bez změny', 'No change'), icon: 'smile', g: 'linear-gradient(135deg,#c1d3fe,#8aa2ff)', apply: reset },
  { id: 'girl', name: t('Dívka', 'Girl'), sub: t('Vyšší a jemnější', 'Higher and softer'), icon: 'venus', g: 'linear-gradient(135deg,#f9a8d4,#a78bfa)', apply: shift(4, 3) },
  { id: 'deep', name: t('Hluboký', 'Deep voice'), sub: t('Basový rádiový hlas', 'Bassy radio voice'), icon: 'waves', g: 'linear-gradient(135deg,#4c66ee,#1b2550)', apply: shift(-4, -2.5) },
  { id: 'kid', name: t('Dítě', 'Kid'), sub: t('Malý a hravý', 'Small and playful'), icon: 'baby', g: 'linear-gradient(135deg,#7dd3fc,#818cf8)', apply: shift(7, 5) },
  { id: 'giant', name: t('Obr', 'Giant'), sub: t('Obrovský a temný', 'Huge and dark'), icon: 'mountain', g: 'linear-gradient(135deg,#6366f1,#312e81)', apply: shift(-8, -6) },
  { id: 'chip', name: t('Veverka', 'Chipmunk'), sub: t('Rychlý a pištivý', 'Squeaky and fast'), icon: 'squirrel', g: 'linear-gradient(135deg,#fcd34d,#fb923c)', apply: shift(12, 0, false) },
  { id: 'robot', name: 'Robot', sub: t('Kovový syntetický', 'Metallic synth'), icon: 'bot', g: 'linear-gradient(135deg,#94a3b8,#475569)', apply: vfx(1, 0.85) },
  { id: 'alien', name: t('Mimozemšťan', 'Alien'), sub: t('Divná barva hlasu', 'Strange timbre'), icon: 'rocket', g: 'linear-gradient(135deg,#5eead4,#6366f1)', apply: shift(3, -6) },
  { id: 'demon', name: t('Démon', 'Demon'), sub: t('Temný dvojhlas', 'Dark double voice'), icon: 'flame', g: 'linear-gradient(135deg,#fb7185,#7f1d1d)', apply: vfx(6, 0.9) },
  { id: 'radio', name: t('Rádio', 'Radio'), sub: t('Starý tranzistor', 'Old transistor'), icon: 'radio', g: 'linear-gradient(135deg,#fdba74,#b45309)', apply: vfx(2, 0.9) },
  { id: 'phone', name: t('Telefon', 'Phone call'), sub: t('Úzké pásmo', 'Narrow band'), icon: 'phone', g: 'linear-gradient(135deg,#86efac,#15803d)', apply: vfx(3, 0.9) },
  { id: 'mega', name: t('Megafon', 'Megaphone'), sub: t('Na demonstraci', 'Crowd control'), icon: 'megaphone', g: 'linear-gradient(135deg,#fca5a5,#dc2626)', apply: vfx(4, 0.85) },
  { id: 'retro', name: t('8-bit', '8-bit'), sub: t('Herní konzole', 'Game console'), icon: 'gamepad-2', g: 'linear-gradient(135deg,#a5b4fc,#7c3aed)', apply: vfx(5, 0.7) },
];

const same = (a, b) => Math.abs(a - b) < 0.05;
export function isActive(p) {
  const e = store.params.effects, probe = JSON.parse(JSON.stringify(store.params.effects));
  p.apply(probe);
  return probe.pitch.on === e.pitch.on && same(probe.pitch.semitones, e.pitch.semitones) && same(probe.pitch.formantSemitones, e.pitch.formantSemitones)
    && probe.voiceFx.type === e.voiceFx.type;
}

export const quickList = () => PRESETS.map((p) => [p.id, p.name, p.icon, (pp) => p.apply(pp.effects), () => isActive(p)]);

export default {
  mount(el) {
    const cards = PRESETS.map((p) => h('button', { class: 'vc', 'aria-pressed': 'false', onclick: () => store.edit((pp) => p.apply(pp.effects)) },
      h('div', { class: 'art', style: '--g:' + p.g, html: ico(p.icon, 52) }),
      h('div', { class: 'txt' }, h('b', {}, p.name), h('small', {}, p.sub))));
    const E = () => store.params.effects;
    const fine = (label, get, set, min, max, step, format, def) => {
      const f = fader({ label, min, max, step, value: get(), def, format, onInput: (v) => store.edit((pp) => set(pp.effects, v)) });
      store.on(() => { if (document.activeElement !== f.querySelector('input')) f.setValue(get()); });
      return f;
    };
    const tune = h('div', { class: 'card stack', style: 'margin-top:16px' },
      h('h2', {}, t('Doladění', 'Fine tune')),
      h('div', { class: 'grid', style: 'grid-template-columns:repeat(auto-fit,minmax(240px,1fr))' },
        fine(t('Výška', 'Pitch'), () => E().pitch.semitones, (e, v) => { e.pitch.on = true; e.pitch.semitones = v; }, -12, 12, 0.5, (v) => fmt.num(v) + t(' půltónů', ' semitones'), 0),
        fine(t('Barva (formant)', 'Timbre (formant)'), () => E().pitch.formantSemitones, (e, v) => { e.pitch.on = true; e.pitch.formantSemitones = v; }, -12, 12, 0.5, (v) => fmt.num(v) + t(' půltónů', ' semitones'), 0),
        fine(t('Síla efektu', 'Effect amount'), () => E().voiceFx.amount, (e, v) => { e.voiceFx.amount = v; }, 0, 1, 0.01, fmt.pct, 0.8)),
      h('p', { class: 'note' }, t('Změna hlasu přidá asi 25 ms zpoždění, jen když je zapnutá. Slyší ji všichni ve vysílání; sám ji uslyšíš s odposlechem „Jak tě slyší ostatní“.',
        'Changing your voice adds about 25 ms of delay, only while it is on. Everyone on air hears it; hear it yourself with the monitor set to "How others hear you".')));
    store.on(() => cards.forEach((c, i) => c.setAttribute('aria-pressed', String(isActive(PRESETS[i])))));
    el.append(h('div', { class: 'head' }, h('div', {}, h('h1', {}, t('Změna hlasu', 'Voice changer')),
      h('p', {}, t('Jedním klikem jiný hlas. Funguje živě v Discordu, hrách i na streamu a jde vypnout kartou „Můj hlas“.',
        'A different voice in one click. Works live in Discord, games and on stream; switch back with "My voice".')))),
      h('div', { class: 'vcgrid' }, ...cards), tune);
  },
};
