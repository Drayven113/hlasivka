import { store, call, live } from './app.js';
import { ico } from './icons.js';
import { h, fmt, fader, toggle, toast, modal } from './widgets.js';
import { t } from './i18n.js';

// 16 pad colours: deep, desaturated tones that keep white text readable.
const COLOURS = ['#4c66ee', '#7b6ff2', '#3fa3e3', '#ec5c86', '#6f98ff', '#9585f8', '#38b2c9', '#1b2550', '#8aa2ff', '#a78bfa', '#5eb1ef', '#f08aa8', '#2f3f8f', '#6366f1', '#22a6b3', '#c084fc'];

// Built-in sounds (synthesized originals, see tools/gen_sounds.py). One click copies them onto the board.
const LIBRARY = [
  ['airhorn', t('Siréna (airhorn)', 'Air horn'), 'megaphone'], ['badumtss', 'Ba-dum-tss', 'drum'], ['applause', t('Potlesk', 'Applause'), 'hand-metal'],
  ['sadtrombone', t('Smutný trombón', 'Sad trombone'), 'frown'], ['tada', t('Ta-dá', 'Ta-da'), 'party-popper'], ['crickets', t('Cvrčci (ticho)', 'Crickets'), 'moon'],
  ['ding', t('Správně!', 'Correct!'), 'bell'], ['buzzer', t('Špatně!', 'Wrong!'), 'x'], ['boing', 'Boing', 'zap'], ['laser', t('Laser', 'Laser'), 'sparkle'],
  ['drumroll', t('Vířivý buben', 'Drum roll'), 'drum'], ['scratch', t('Škrábnutí desky', 'Record scratch'), 'disc-3'], ['whoosh', 'Whoosh', 'wind'],
  ['boom', 'Boom', 'flame'], ['suspense', t('Napětí', 'Suspense'), 'siren'],
];

export default {
  mount(el) {
    const grid = h('div', { class: 'pads' });
    const duck = fader({ label: t('Ztišení hlasu při přehrávání', 'Lower my voice while a sound plays'), min: -30, max: 0, step: 1, value: store.state.settings.duckDb ?? -8, def: -8, format: fmt.db, onInput: (v) => call('setSettings', { duckDb: v }) });

    async function add() {
      const f = await call('pads.pickFile');
      if (!f.ok || !f.path) return;
      const name = f.path.split(/[\\/]/).pop().replace(/\.[^.]+$/, '');
      const r = await call('pads.add', { filePath: f.path, name });
      if (r.ok) { store.state.pads.push(r.pad); render(); }
    }
    function edit(p) {
      const name = h('input', { class: 'input', value: p.name, 'aria-label': t('Název', 'Name') });
      const hk = h('input', { class: 'input', value: p.hotkey || '', placeholder: t('Stiskni klávesu…', 'Press a key…'), readonly: true, 'aria-label': t('Klávesová zkratka', 'Shortcut') });
      hk.addEventListener('keydown', (e) => {
        e.preventDefault();
        if (e.key === 'Escape') return;
        if (e.key === 'Backspace' || e.key === 'Delete') { hk.value = ''; return; }
        if (['Control', 'Shift', 'Alt', 'Meta'].includes(e.key)) return;
        hk.value = [e.ctrlKey && 'Ctrl', e.altKey && 'Alt', e.shiftKey && 'Shift', e.key.length === 1 ? e.key.toUpperCase() : e.key].filter(Boolean).join('+');
      });
      const gain = fader({ label: t('Hlasitost', 'Volume'), min: -30, max: 6, step: 0.5, value: p.gainDb, def: -6, format: fmt.db });
      const toB = toggle({ label: t('Do mikrofonu', 'Into the mic'), checked: p.destinations.broadcast }), toM = toggle({ label: t('Do sluchátek', 'Into headphones'), checked: p.destinations.monitor }), loop = toggle({ label: t('Smyčka', 'Loop'), checked: p.loop });
      const cols = h('div', { class: 'row', role: 'radiogroup', 'aria-label': t('Barva', 'Colour') });
      let colour = p.colour;
      COLOURS.forEach((c, i) => cols.append(h('button', { type: 'button', role: 'radio', 'aria-checked': String(i === colour), 'aria-label': t('Barva ', 'Colour ') + (i + 1), style: `all:unset;cursor:pointer;width:24px;height:24px;border-radius:6px;background:${c};outline:${i === colour ? '2px solid #0f1115' : '0'};outline-offset:2px`, onclick: (e) => { colour = i; [...cols.children].forEach((b, j) => { b.style.outline = j === i ? '2px solid #0f1115' : '0'; b.setAttribute('aria-checked', String(j === i)); }); } })));
      modal(t('Upravit zvuk', 'Edit sound'), h('div', { class: 'stack' }, h('label', { class: 'field' }, t('Název', 'Name'), name), h('label', { class: 'field' }, t('Klávesová zkratka (v aplikaci; globálně ve Windows po zapnutí v Nastavení)', 'Shortcut (in the app; system-wide after enabling it in Settings)'), hk), gain,
        h('div', { class: 'row' }, h('label', { class: 'chip' }, toB, t('Do mikrofonu', 'Into the mic')), h('label', { class: 'chip' }, toM, t('Do sluchátek', 'Into headphones')), h('label', { class: 'chip' }, loop, t('Smyčka', 'Loop'))), cols),
      [[t('Odebrat', 'Remove'), 'ghost', async () => { const r = await call('pads.remove', { id: p.id }); if (r.ok) { store.state.pads = r.pads; render(); } }],
        [t('Zrušit', 'Cancel'), 'ghost'],
        [t('Uložit', 'Save'), 'primary', async () => {
          const r = await call('pads.update', { id: p.id, name: name.value.trim() || p.name, hotkey: hk.value, gainDb: gain.getValue(), loop: loop.querySelector('input').checked, colour,
            destinations: { broadcast: toB.querySelector('input').checked, monitor: toM.querySelector('input').checked } });
          if (r.ok) { Object.assign(p, r.pad); render(); }
        }]]);
    }
    function render() {
      const list = store.state.pads || [];
      if (!list.length) {
        grid.replaceChildren(h('div', { class: 'empty', style: 'grid-column:1/-1' }, h('h3', {}, t('Zatím žádné zvuky', 'No sounds yet')), h('p', {}, t('Přidej WAV, MP3, FLAC nebo OGG. Zvuk půjde do mikrofonu i do tvých sluchátek a hlas se při něm ztiší.', 'Add WAV, MP3, FLAC or OGG. The sound goes into the mic and your headphones, and your voice ducks under it.')), h('button', { class: 'btn primary', onclick: add }, t('Přidat první zvuk', 'Add your first sound'))));
        return;
      }
      grid.replaceChildren(...list.map((p) => {
        const pad = h('div', { class: 'pad', 'data-id': p.id, style: `--pc:${COLOURS[p.colour % 16]}` },
          h('button', { class: 'hit', title: t('Přehrát', 'Play') + (p.hotkey ? ' (' + p.hotkey + ')' : ''), onclick: () => call('pads.play', { id: p.id }) },
            h('b', {}, p.name), h('small', {}, [p.hotkey || t('bez zkratky', 'no shortcut'), p.loop ? t('smyčka', 'loop') : ''].filter(Boolean).join(' · '))),
          h('div', { class: 'ctl' }, h('div', { class: 'row between' },
            h('span', { class: 'chip' }, [p.destinations.broadcast && t('Mikrofon', 'Mic'), p.destinations.monitor && t('Sluchátka', 'Headphones')].filter(Boolean).join(' + ') || t('Nikam', 'Nowhere')),
            h('button', { class: 'btn ghost small', onclick: () => edit(p) }, t('Upravit', 'Edit')))));
        return pad;
      }), h('button', { class: 'pad', style: 'all:unset;cursor:pointer;border:2px dashed var(--line2);border-radius:18px;display:grid;place-items:center;min-height:140px;color:var(--mute)', onclick: add }, t('+ Přidat zvuk', '+ Add sound')));
    }
    live.subs.meters.add((m) => {
      if (el.offsetParent === null) return;
      grid.querySelectorAll('.pad[data-id]').forEach((p) => p.classList.toggle('playing', m.padsPlaying.includes(p.dataset.id)));
    });
    addEventListener('keydown', (e) => {
      if (e.target.closest('input,select,textarea') || document.querySelector('.modal')) return;
      const k = [e.ctrlKey && 'Ctrl', e.altKey && 'Alt', e.shiftKey && 'Shift', e.key.length === 1 ? e.key.toUpperCase() : e.key].filter(Boolean).join('+');
      const p = (store.state.pads || []).find((x) => x.hotkey && x.hotkey === k);
      if (p) { e.preventDefault(); call('pads.play', { id: p.id }); }
    });
    store.on((what) => { if (what === 'state') render(); });
    const library = h('div', { class: 'lib' }, ...LIBRARY.map(([id, name, icon]) => h('div', { class: 'libi', style: '--c:var(--blue)' },
      h('span', { class: 'ic', html: ico(icon, 17) }), h('b', {}, name),
      h('button', { class: 'btn small ghost', 'aria-label': t('Přidat ', 'Add ') + name, html: ico('plus', 16), onclick: async () => {
        const r = await call('pads.addBuiltin', { id, name });
        if (r.ok) { store.state.pads.push(r.pad); render(); toast('info', t('Přidáno: ', 'Added: ') + name); }
      } }))));
    el.append(
      h('div', { class: 'head' }, h('div', {}, h('h1', {}, 'Soundboard'), h('p', {}, t('Zvuky do mikrofonu na jedno kliknutí nebo klávesu. Instant Replay uloží posledních 30 s toho, co slyší ostatní.', 'Sounds into your mic with one click or key. Instant Replay saves the last 30 s of what others hear.'))),
        h('div', { class: 'row' },
          h('button', { class: 'btn', onclick: async () => { const r = await call('replay.save'); if (r.ok) toast('info', t('Uloženo: ', 'Saved: ') + r.path.split(/[\\/]/).pop()); } }, t('Uložit posledních 30 s', 'Save last 30 s')),
          h('button', { class: 'btn', onclick: () => call('pads.stopAll') }, t('Zastavit vše', 'Stop all')))),
      h('div', { class: 'card', style: 'margin-bottom:14px;max-width:420px' }, duck),
      grid,
      h('h2', { style: 'margin:30px 0 6px' }, t('Knihovna zvuků', 'Sound library')),
      h('p', { class: 'muted', style: 'margin-bottom:14px' }, t('Vlastní syntetizované zvuky Hlasivky, volně k použití. Plusem je přidáš na tabuli.', 'Hlasivka\'s own synthesized sounds, free to use. Add them to your board with the plus.')),
      library);
    render();
  },
};
