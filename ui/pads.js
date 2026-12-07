import { store, call, live } from './app.js';
import { h, fmt, fader, toggle, toast, modal } from './widgets.js';

// 16 pad colours: deep, desaturated tones that keep white text readable.
const COLOURS = ['#3a3270', '#5b2f5e', '#1f4f5c', '#1f5a4f', '#5c4a24', '#5a2a35', '#2a3f73', '#4a3a86', '#6e3352', '#2f5770', '#2d6650', '#6b5530', '#61402a', '#1f5f63', '#3d3a5c', '#563a7a'];

export default {
  mount(el) {
    const grid = h('div', { class: 'pads' });
    const duck = fader({ label: 'Ztišení hlasu při přehrávání', min: -30, max: 0, step: 1, value: store.state.settings.duckDb ?? -8, def: -8, format: fmt.db, onInput: (v) => call('setSettings', { duckDb: v }) });

    async function add() {
      const f = await call('pads.pickFile');
      if (!f.ok || !f.path) return;
      const name = f.path.split(/[\\/]/).pop().replace(/\.[^.]+$/, '');
      const r = await call('pads.add', { filePath: f.path, name });
      if (r.ok) { store.state.pads.push(r.pad); render(); }
    }
    function edit(p) {
      const name = h('input', { class: 'input', value: p.name, 'aria-label': 'Název' });
      const hk = h('input', { class: 'input', value: p.hotkey || '', placeholder: 'Stiskni klávesu…', readonly: true, 'aria-label': 'Klávesová zkratka' });
      hk.addEventListener('keydown', (e) => {
        e.preventDefault();
        if (e.key === 'Escape') return;
        if (e.key === 'Backspace' || e.key === 'Delete') { hk.value = ''; return; }
        if (['Control', 'Shift', 'Alt', 'Meta'].includes(e.key)) return;
        hk.value = [e.ctrlKey && 'Ctrl', e.altKey && 'Alt', e.shiftKey && 'Shift', e.key.length === 1 ? e.key.toUpperCase() : e.key].filter(Boolean).join('+');
      });
      const gain = fader({ label: 'Hlasitost', min: -30, max: 6, step: 0.5, value: p.gainDb, def: -6, format: fmt.db });
      const toB = toggle({ label: 'Do mikrofonu', checked: p.destinations.broadcast }), toM = toggle({ label: 'Do sluchátek', checked: p.destinations.monitor }), loop = toggle({ label: 'Smyčka', checked: p.loop });
      const cols = h('div', { class: 'row', role: 'radiogroup', 'aria-label': 'Barva' });
      let colour = p.colour;
      COLOURS.forEach((c, i) => cols.append(h('button', { type: 'button', role: 'radio', 'aria-checked': String(i === colour), 'aria-label': 'Barva ' + (i + 1), style: `all:unset;cursor:pointer;width:24px;height:24px;border-radius:6px;background:${c};outline:${i === colour ? '2px solid #6fe3d0' : '0'};outline-offset:2px`, onclick: (e) => { colour = i; [...cols.children].forEach((b, j) => { b.style.outline = j === i ? '2px solid #6fe3d0' : '0'; b.setAttribute('aria-checked', String(j === i)); }); } })));
      modal('Upravit zvuk', h('div', { class: 'stack' }, h('label', { class: 'field' }, 'Název', name), h('label', { class: 'field' }, 'Klávesová zkratka (v aplikaci; globálně ve Windows po zapnutí v Nastavení)', hk), gain,
        h('div', { class: 'row' }, h('label', { class: 'chip' }, toB, 'Do mikrofonu'), h('label', { class: 'chip' }, toM, 'Do sluchátek'), h('label', { class: 'chip' }, loop, 'Smyčka')), cols),
      [['Odebrat', 'ghost', async () => { const r = await call('pads.remove', { id: p.id }); if (r.ok) { store.state.pads = r.pads; render(); } }],
        ['Zrušit', 'ghost'],
        ['Uložit', 'primary', async () => {
          const r = await call('pads.update', { id: p.id, name: name.value.trim() || p.name, hotkey: hk.value, gainDb: gain.getValue(), loop: loop.querySelector('input').checked, colour,
            destinations: { broadcast: toB.querySelector('input').checked, monitor: toM.querySelector('input').checked } });
          if (r.ok) { Object.assign(p, r.pad); render(); }
        }]]);
    }
    function render() {
      const list = store.state.pads || [];
      if (!list.length) {
        grid.replaceChildren(h('div', { class: 'empty', style: 'grid-column:1/-1' }, h('h3', {}, 'Zatím žádné zvuky'), h('p', {}, 'Přidej WAV, MP3, FLAC nebo OGG. Zvuk půjde do mikrofonu i do tvých sluchátek a hlas se při něm ztiší.'), h('button', { class: 'btn primary', onclick: add }, 'Přidat první zvuk')));
        return;
      }
      grid.replaceChildren(...list.map((p) => {
        const pad = h('div', { class: 'pad', 'data-id': p.id, style: `--pc:${COLOURS[p.colour % 16]}` },
          h('button', { class: 'hit', title: 'Přehrát' + (p.hotkey ? ' (' + p.hotkey + ')' : ''), onclick: () => call('pads.play', { id: p.id }) },
            h('b', {}, p.name), h('small', {}, [p.hotkey || 'bez zkratky', p.loop ? 'smyčka' : ''].filter(Boolean).join(' · '))),
          h('div', { class: 'ctl' }, h('div', { class: 'row between' },
            h('span', { class: 'chip' }, [p.destinations.broadcast && 'Mikrofon', p.destinations.monitor && 'Sluchátka'].filter(Boolean).join(' + ') || 'Nikam'),
            h('button', { class: 'btn ghost small', onclick: () => edit(p) }, 'Upravit'))));
        return pad;
      }), h('button', { class: 'pad', style: 'all:unset;cursor:pointer;border:1px dashed var(--line2);border-radius:12px;display:grid;place-items:center;min-height:140px;color:var(--mute)', onclick: add }, '+ Přidat zvuk'));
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
    el.append(
      h('div', { class: 'head' }, h('div', {}, h('h1', {}, 'Soundboard'), h('p', {}, 'Zvuky do mikrofonu na jedno kliknutí nebo klávesu. Instant Replay uloží posledních 30 s toho, co slyší ostatní.')),
        h('div', { class: 'row' },
          h('button', { class: 'btn', onclick: async () => { const r = await call('replay.save'); if (r.ok) toast('info', 'Uloženo: ' + r.path.split(/[\\/]/).pop()); } }, 'Uložit posledních 30 s'),
          h('button', { class: 'btn', onclick: () => call('pads.stopAll') }, 'Zastavit vše'))),
      h('div', { class: 'card', style: 'margin-bottom:14px;max-width:420px' }, duck),
      grid);
    render();
  },
};
