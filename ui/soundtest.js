import { store, call } from './app.js';
import { h, fmt } from './widgets.js';
import { t } from './i18n.js';
import { ico } from './icons.js';

// Sound test: one take recorded twice at the same moment (raw mic + what others hear), then play either one into the
// headphones and compare the numbers. This is the proof that the chain actually helps.
export default {
  mount(el) {
    const SECS = 8;
    let poll = null, result = null;
    const recBtn = h('button', { class: 'bigrec', 'aria-label': t('Nahrát ukázku', 'Record a take'), html: ico('mic', 36) });
    const recText = h('p', { class: 'muted', style: 'text-align:center' }, t('Klikni a mluv nebo zpívej ', 'Click and talk or sing for ') + SECS + t(' s. Nahraju syrový mikrofon i to, co slyší ostatní.', ' s. I record the raw mic and what others hear.'));
    const takes = h('div', { class: 'tgrid' });
    const summary = h('div');

    const take = (title, sub, colour, d, which) => {
      const wave = h('div', { class: 'wave', style: '--c:' + colour, 'aria-hidden': 'true' }, ...d.envelope.map((v) => h('i', { style: `height:${Math.max(2, Math.min(100, ((20 * Math.log10(v + 1e-6) + 60) / 60) * 100)).toFixed(1)}%` })));
      const btn = h('button', { class: 'play', style: '--c:' + colour, 'aria-label': t('Přehrát: ', 'Play: ') + title, html: ico('play', 24) });
      btn.onclick = async () => {
        await call('test.play', { which });
        document.querySelectorAll('.take .play').forEach((b) => { b.innerHTML = ico('play', 24); });
        btn.innerHTML = ico('square', 22);
        watch();
      };
      return h('div', { class: 'card take', style: '--c:' + colour },
        h('div', { class: 'row between' }, h('div', {}, h('h2', {}, title), h('p', { class: 'muted' }, sub)), btn), wave,
        h('div', { class: 'stats' },
          h('div', { class: 'stat' }, h('b', {}, fmt.num(d.noiseDb, 0) + ' dB'), h('span', {}, t('Šum v pauzách', 'Noise in pauses'))),
          h('div', { class: 'stat' }, h('b', {}, fmt.num(d.voiceDb, 0) + ' dB'), h('span', {}, t('Hlas', 'Voice'))),
          h('div', { class: 'stat' }, h('b', {}, fmt.num(d.snrDb, 0) + ' dB'), h('span', {}, t('Odstup hlas/šum', 'Voice-to-noise')))));
    };
    function render() {
      if (!result) { takes.replaceChildren(); summary.replaceChildren(); return; }
      const { raw, processed } = result;
      takes.replaceChildren(take(t('Před', 'Before'), t('Syrový mikrofon', 'Raw mic'), 'var(--violet)', raw, 'raw'), take(t('Po', 'After'), t('Co slyší ostatní (', 'What others hear (') + store.state.profile.name + ')', 'var(--teal)', processed, 'processed'));
      const dn = raw.noiseDb - processed.noiseDb, ds = processed.snrDb - raw.snrDb;
      const pill = (v, good, txt) => h('span', { class: 'delta' + (good ? '' : ' neg') }, (v >= 0 ? '+' : '−') + fmt.num(Math.abs(v), 0) + ' dB ' + txt);
      summary.replaceChildren(h('div', { class: 'card row', style: 'margin-top:16px;gap:10px' },
        h('b', { style: 'font-size:17px;margin-right:6px' }, t('Výsledek', 'Result')),
        pill(dn, dn >= 0, t('méně šumu', 'less noise')), pill(ds, ds >= 0, t('lepší odstup', 'better separation')),
        h('span', { class: 'muted' }, processed.peakDb > -0.5 ? t('Pozor, špičky se blíží 0 dB.', 'Careful, peaks are close to 0 dB.') : t('Špička ', 'Peak ') + fmt.num(processed.peakDb, 1) + t(' dBFS, bez přebuzení.', ' dBFS, no clipping.'))));
    }
    function watch() {
      clearInterval(poll);
      poll = setInterval(async () => {
        const s = await call('test.status');
        if (!s.ok) return clearInterval(poll);
        if (s.state === 'recording') recText.textContent = t('Nahrávám… ', 'Recording… ') + fmt.num(Math.max(0, SECS - s.positionS), 1) + ' s';
        if (s.state === 'idle') {
          clearInterval(poll);
          if (recBtn.classList.contains('on')) {
            recBtn.classList.remove('on');
            recText.textContent = t('Hotovo. Pusť si obě verze do sluchátek a porovnej.', 'Done. Play both versions in your headphones and compare.');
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
      h('div', { class: 'head' }, h('div', {}, h('h1', {}, t('Test zvuku', 'Sound test')), h('p', {}, t('Nahraj krátkou ukázku a poslechni si ji před a po úpravě. Čísla ukážou, kolik šumu zmizelo a o kolik se zlepšil odstup hlasu od šumu.', 'Record a short take and listen to it before and after processing. The numbers show how much noise is gone and how much clearer your voice stands out.')))),
      h('div', { class: 'card', style: 'display:grid;justify-items:center;gap:14px;padding:30px;margin-bottom:16px' }, recBtn, recText,
        h('p', { class: 'note' }, t('Přehrává se do sluchátek, na dobu přehrávání se ztlumí živý odposlech.', 'Plays into your headphones; the live monitor is muted while it plays.'))),
      takes, summary);
  },
};
