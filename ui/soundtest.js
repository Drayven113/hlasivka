import { store, call } from './app.js';
import { h, fmt } from './widgets.js';
import { ico } from './icons.js';

// Sound test: one take recorded twice at the same moment (raw mic + what others hear), then play either one into the
// headphones and compare the numbers. This is the proof that the chain actually helps.
export default {
  mount(el) {
    const SECS = 8;
    let poll = null, result = null;
    const recBtn = h('button', { class: 'bigrec', 'aria-label': 'Nahrát ukázku', html: ico('mic', 36) });
    const recText = h('p', { class: 'muted', style: 'text-align:center' }, 'Klikni a mluv nebo zpívej ' + SECS + ' s. Nahraju syrový mikrofon i to, co slyší ostatní.');
    const takes = h('div', { class: 'tgrid' });
    const summary = h('div');

    const take = (title, sub, colour, d, which) => {
      const wave = h('div', { class: 'wave', style: '--c:' + colour, 'aria-hidden': 'true' }, ...d.envelope.map((v) => h('i', { style: `height:${Math.max(2, Math.min(100, ((20 * Math.log10(v + 1e-6) + 60) / 60) * 100)).toFixed(1)}%` })));
      const btn = h('button', { class: 'play', style: '--c:' + colour, 'aria-label': 'Přehrát: ' + title, html: ico('play', 24) });
      btn.onclick = async () => {
        await call('test.play', { which });
        document.querySelectorAll('.take .play').forEach((b) => { b.innerHTML = ico('play', 24); });
        btn.innerHTML = ico('square', 22);
        watch();
      };
      return h('div', { class: 'card take', style: '--c:' + colour },
        h('div', { class: 'row between' }, h('div', {}, h('h2', {}, title), h('p', { class: 'muted' }, sub)), btn), wave,
        h('div', { class: 'stats' },
          h('div', { class: 'stat' }, h('b', {}, fmt.num(d.noiseDb, 0) + ' dB'), h('span', {}, 'Šum v pauzách')),
          h('div', { class: 'stat' }, h('b', {}, fmt.num(d.voiceDb, 0) + ' dB'), h('span', {}, 'Hlas')),
          h('div', { class: 'stat' }, h('b', {}, fmt.num(d.snrDb, 0) + ' dB'), h('span', {}, 'Odstup hlas/šum'))));
    };
    function render() {
      if (!result) { takes.replaceChildren(); summary.replaceChildren(); return; }
      const { raw, processed } = result;
      takes.replaceChildren(take('Před', 'Syrový mikrofon', 'var(--violet)', raw, 'raw'), take('Po', 'Co slyší ostatní (' + store.state.profile.name + ')', 'var(--teal)', processed, 'processed'));
      const dn = raw.noiseDb - processed.noiseDb, ds = processed.snrDb - raw.snrDb;
      const pill = (v, good, txt) => h('span', { class: 'delta' + (good ? '' : ' neg') }, (v >= 0 ? '+' : '−') + fmt.num(Math.abs(v), 0) + ' dB ' + txt);
      summary.replaceChildren(h('div', { class: 'card row', style: 'margin-top:16px;gap:10px' },
        h('b', { style: 'font-size:17px;margin-right:6px' }, 'Výsledek'),
        pill(dn, dn >= 0, 'méně šumu'), pill(ds, ds >= 0, 'lepší odstup'),
        h('span', { class: 'muted' }, processed.peakDb > -0.5 ? 'Pozor, špičky se blíží 0 dB.' : 'Špička ' + fmt.num(processed.peakDb, 1) + ' dBFS, bez přebuzení.')));
    }
    function watch() {
      clearInterval(poll);
      poll = setInterval(async () => {
        const s = await call('test.status');
        if (!s.ok) return clearInterval(poll);
        if (s.state === 'recording') recText.textContent = 'Nahrávám… ' + fmt.num(Math.max(0, SECS - s.positionS), 1) + ' s';
        if (s.state === 'idle') {
          clearInterval(poll);
          if (recBtn.classList.contains('on')) {
            recBtn.classList.remove('on');
            recText.textContent = 'Hotovo. Pusť si obě verze do sluchátek a porovnej.';
            const a = await call('test.analyze');
            if (a.ok) { result = a; render(); }
          }
          document.querySelectorAll('.take .play').forEach((b) => { b.innerHTML = ico('play', 24); });
        }
      }, 120);
    }
    recBtn.onclick = async () => {
      if (recBtn.classList.contains('on')) { await call('test.stop'); return; }
      const r = await call('test.record', { seconds: SECS });
      if (!r.ok) return;
      recBtn.classList.add('on');
      watch();
    };
    el.append(
      h('div', { class: 'head' }, h('div', {}, h('h1', {}, 'Test zvuku'), h('p', {}, 'Nahraj krátkou ukázku a poslechni si ji před a po úpravě. Čísla ukážou, kolik šumu zmizelo a o kolik se zlepšil odstup hlasu od šumu.'))),
      h('div', { class: 'card', style: 'display:grid;justify-items:center;gap:14px;padding:30px;margin-bottom:16px' }, recBtn, recText,
        h('p', { class: 'note' }, 'Přehrává se do sluchátek, na dobu přehrávání se ztlumí živý odposlech.')),
      takes, summary);
  },
};
