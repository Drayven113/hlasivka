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
            if (a.ok) { result = a; render(); advise(a); }
          }
          document.querySelectorAll('.take .play').forEach((b) => { b.innerHTML = ico('play', 24); });
        }
      }, 120);
    }
    // Recommendations from the take: what to change for this mic and room, each with a one-click fix.
    const recs = h('div', { class: 'rec-list' });
    const recCard = h('div', { class: 'card stack', hidden: true, style: 'margin-top:16px' }, h('h2', {}, t('Doporučení pro tvůj mikrofon', 'Recommendations for your mic')), recs);
    function advise(a) {
      const raw = a.raw, pr = a.processed, P = store.params, list = [];
      const item = (icon, text, label, fix) => list.push(h('div', { class: 'rec-item', style: '--c:var(--blue)' }, h('span', { class: 'ic', html: ico(icon, 18) }), h('span', {}, text),
        fix ? h('button', { class: 'btn small primary', onclick: (e) => { store.edit(fix); e.currentTarget.disabled = true; e.currentTarget.textContent = t('Hotovo', 'Done'); } }, label) : h('span', { class: 'chip' }, ico('check', 13), 'OK')));
      if (raw.voiceDb < -30) item('mic', t('Hlas je hodně tichý. Přidám vstupní zesílení.', 'Your voice is very quiet. I\'ll add input gain.'), t('Zesílit', 'Boost'), (p) => { p.input.gainDb = Math.min(24, p.input.gainDb + Math.min(12, -24 - raw.voiceDb)); });
      else if (raw.peakDb > -2) item('triangle-alert', t('Mikrofon se přebuzuje. Ztlumím vstup.', 'The mic is clipping. I\'ll lower the input.'), t('Ztlumit', 'Lower'), (p) => { p.input.gainDb = Math.max(-24, p.input.gainDb - 6); });
      else item('mic', t('Hlasitost mikrofonu je v pořádku.', 'Mic level is fine.'));
      if (raw.noiseDb > -50) item('waves', t('V místnosti je dost šumu. Doporučuju silnější odšumění.', 'There\'s quite a lot of room noise. Stronger noise removal is recommended.'), t('Silnější odšumění', 'Stronger cleanup'), (p) => { p.denoise.on = true; p.denoise.amount = 0.95; p.denoise.spectralReductionDb = 18; });
      else if (raw.noiseDb < -65 && P.denoise.amount > 0.6) item('sparkles', t('Máš tiché prostředí. Jemnější odšumění zachová přirozenější hlas.', 'Your room is quiet. Gentler noise removal keeps the voice more natural.'), t('Přirozenější', 'More natural'), (p) => { p.denoise.amount = 0.5; p.denoise.spectralReductionDb = 8; });
      else item('sparkles', t('Odšumění sedí k tvé místnosti.', 'Noise removal suits your room.'));
      if (pr.voiceDb < -24) item('volume-2', t('Po úpravě jsi pořád tišší, než je běžné. Přidám hlasitost a vyrovnání hlasu.', 'After processing you\'re still quieter than usual. I\'ll add level and voice levelling.'), t('Hlasitěji', 'Louder'), (p) => { p.comp.makeupDb = Math.min(24, p.comp.makeupDb + Math.min(10, -18 - pr.voiceDb)); p.leveler.on = true; });
      if (raw.snrDb < 25) item('ear', t('Hlas se od pozadí moc neodlišuje. Pomůže zapnout „Hlas na dálku“ a mluvit blíž k mikrofonu.', 'Your voice doesn\'t stand out from the background much. Turn on "Distance voice" and talk closer to the mic.'), t('Zapnout', 'Turn on'), (p) => { p.leveler.on = true; });
      recs.replaceChildren(...list);
      recCard.hidden = false;
    }
    recBtn.onclick = async () => {
      if (recBtn.classList.contains('on')) { await call('test.stop'); return; }
      const r = await call('test.record', { seconds: SECS });
      if (!r.ok) return;
      recBtn.classList.add('on');
      watch();
    };
    el.append(
      h('div', { class: 'head' }, h('div', {}, h('h1', {}, t('Kontrola mikrofonu', 'Mic check')), h('p', {}, t('Promluv 8 sekund. Hlasivka tě poslechne, ukáže rozdíl před a po a navrhne nastavení přesně pro tvůj mikrofon.', 'Talk for 8 seconds. Hlasivka listens, shows the before/after difference and suggests settings for exactly your mic.')))),
      h('div', { class: 'card', style: 'display:grid;justify-items:center;gap:14px;padding:30px;margin-bottom:16px' }, recBtn, recText,
        h('p', { class: 'note' }, t('Přehrává se do sluchátek, na dobu přehrávání se ztlumí živý odposlech.', 'Plays into your headphones; the live monitor is muted while it plays.'))),
      recCard, takes, summary);
  },
};
