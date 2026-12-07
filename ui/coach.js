import { call, live } from './app.js';
import { h, fmt, fitCanvas, noteName, select, toast } from './widgets.js';

const EX = [
  { id: 'S1', tag: 'Zpěv · rozcvička', name: 'Rozezpívání', goal: 'Bezpečný start. Odemkne test rozsahu.', how: 'Brumendo, lip trill nebo „ú“ do brčka po dobu 60 s s plynulými sirénami nahoru a dolů. Jemně, bez tlaku.', secs: 60 },
  { id: 'S2', tag: 'Zpěv', name: 'Rozsah', goal: 'Nejnižší a nejvyšší pohodlný tón.', how: 'Zpívej „á“ od nejnižšího pohodlného tónu plynule nahoru k nejvyššímu. Nic nenuť.', secs: 12, warm: true },
  { id: 'S3', tag: 'Zpěv', name: 'Trefa tónu', goal: 'Přesnost v centech.', how: 'Pusť si cílový tón, pak ho zazpívej na „á“ a vydrž asi 3 s.', secs: 4, target: true },
  { id: 'S6', tag: 'Zpěv', name: 'Držený tón', goal: 'Stabilita a vibrato.', how: 'Vydrž jeden pohodlný tón 6 s co nejrovněji. Vibrato je OK, ale ať je pravidelné.', secs: 7 },
  { id: 'S7', tag: 'Zpěv · dech', name: 'Výdrž', goal: 'Jak dlouho udržíš tón na jeden nádech.', how: 'Nadechni se, pak zpívej „á“ v pohodlné výšce a síle, dokud ti nedojde dech. Stopni, až skončíš.', secs: 40, open: true },
  { id: 'T1', tag: 'Mluvení', name: 'Výška řeči', goal: 'Tvůj přirozený střed a rozsah v řeči.', how: 'Mluv 20 s volně, třeba co jsi dnes dělal. Pak si výsledek ulož jako výchozí.', secs: 20, baseline: true },
  { id: 'T5', tag: 'Mluvení', name: 'Živá intonace', goal: 'Méně monotónní projev než tvůj výchozí.', how: 'Převyprávěj 20 s krátký příběh, jako bys ho vyprávěl kamarádům: s důrazem, otázkami a pauzami.', secs: 20 },
];
const LABELS = {
  pass: ['Splněno', (v) => (v ? 'ano' : 'ne')], voicedS: ['Znělý čas', (v) => fmt.num(v, 0) + ' s'], longestBreakS: ['Nejdelší pauza', (v) => fmt.num(v, 1) + ' s'],
  lowNote: ['Nejnižší', (v) => v], highNote: ['Nejvyšší', (v) => v], cracks: ['Zlomy', (v) => v],
  meanCents: ['Odchylka', (v) => (v >= 0 ? '+' : '−') + fmt.num(Math.abs(v), 0) + ' c'], sdCents: ['Rozptyl', (v) => fmt.num(v, 1) + ' c'],
  durationS: ['Délka', (v) => fmt.num(v, 1) + ' s'], driftCentsPerS: ['Drift', (v) => fmt.num(v, 1) + ' c/s'], vibratoRateHz: ['Vibrato', (v) => fmt.num(v, 1) + ' Hz'], vibratoExtentCents: ['Rozkmit vibráta', (v) => fmt.num(v, 0) + ' c'],
  mptS: ['Výdrž', (v) => fmt.num(v, 1) + ' s'], medianHz: ['Střed řeči', (v) => Math.round(v) + ' Hz'], sdSemitones: ['Melodie (SD)', (v) => fmt.num(v, 1) + ' půltónu'], rangeSemitones: ['Rozsah', (v) => fmt.num(v, 1) + ' půltónů'],
  sdRatio: ['Melodičnost vs. výchozí', (v) => '×' + fmt.num(v, 2)], rangeRatio: ['Rozsah vs. výchozí', (v) => '×' + fmt.num(v, 2)], score: ['Skóre', (v) => Math.round(v) + ' / 100'],
};
const TIER = { great: 'Skvělé', good: 'Dobré', ok: 'OK', miss: 'Mimo' };

let audioCtx = null;
function playTone(midi) {
  try {
    audioCtx ||= new AudioContext();
    const o = audioCtx.createOscillator(), g = audioCtx.createGain(), t = audioCtx.currentTime;
    o.type = 'triangle'; o.frequency.value = 440 * 2 ** ((midi - 69) / 12);
    g.gain.setValueAtTime(0, t); g.gain.linearRampToValueAtTime(0.25, t + 0.05); g.gain.setValueAtTime(0.25, t + 1.2); g.gain.linearRampToValueAtTime(0, t + 1.5);
    o.connect(g).connect(audioCtx.destination); o.start(t); o.stop(t + 1.6);
  } catch { toast('warn', 'Tón se nepodařilo přehrát.'); }
}

export default {
  mount(el) {
    let checkin = null, warmedUp = false, lastT1 = null;
    // ---- tuner
    const note = h('div', { class: 'notebig' }, '—'), hz = h('div', { class: 'muted num' }, ''), needle = h('i'), cTxt = h('div', { class: 'num muted' }, '');
    const c = h('canvas', { 'aria-hidden': 'true' });
    const trace = [];
    live.subs.pitch.add((p) => {
      trace.push(p.midi || 0); if (trace.length > 300) trace.shift();
      if (el.offsetParent === null) return;
      note.textContent = p.midi ? p.noteCs : '–'; note.classList.toggle('idle', !p.midi);
      hz.textContent = p.midi ? fmt.num(p.hz, 1) + ' Hz' : 'Zazpívej nebo řekni „á“';
      needle.style.left = 50 + Math.max(-50, Math.min(50, p.cents)) + '%';
      needle.classList.toggle('in', !!p.midi && Math.abs(p.cents) <= 20);
      cTxt.textContent = p.midi ? (p.cents >= 0 ? '+' : '−') + Math.abs(Math.round(p.cents)) + ' centů' : '';
    });
    (function frame() {
      requestAnimationFrame(frame);
      if (el.offsetParent === null) return;
      const { ctx, w, h: H, dpr } = fitCanvas(c);
      const voiced = trace.filter(Boolean);
      const centre = voiced.length ? Math.round(voiced.slice(-60).reduce((a, b) => a + b, 0) / Math.min(60, voiced.length)) : 57;
      const lo = centre - 7, hi = centre + 7, yOf = (m) => H - ((m - lo) / (hi - lo)) * H;
      ctx.clearRect(0, 0, w, H);
      for (let m = lo; m <= hi; m++) {
        const y = yOf(m), black = [1, 3, 6, 8, 10].includes(((m % 12) + 12) % 12);
        ctx.fillStyle = black ? '#170b1b' : '#1c0f21'; ctx.fillRect(0, y - H / 28, w, H / 14);
        ctx.fillStyle = '#6b5a73'; ctx.font = `${10 * dpr}px Inter`; ctx.fillText(noteName(m), 6 * dpr, y + 3 * dpr);
      }
      const dx = w / 300;
      ctx.lineWidth = 3 * dpr; ctx.lineCap = 'round'; ctx.strokeStyle = '#c9a6e0';
      ctx.beginPath(); let pen = false;
      trace.forEach((m, i) => { const x = w - (trace.length - i) * dx; if (!m) { pen = false; return; } const y = yOf(m); pen ? ctx.lineTo(x, y) : ctx.moveTo(x, y); pen = true; });
      ctx.stroke();
    })();

    // ---- bests & history
    const stats = h('div', { class: 'stats' }), spark = h('div');
    async function loadHistory() {
      const r = await call('coach.history');
      if (!r.ok) return;
      const b = r.bests || {};
      const S = (v, l) => h('div', { class: 'stat' }, h('b', {}, v), h('span', {}, l));
      stats.replaceChildren(
        S(b.bestPitchScore ? Math.round(b.bestPitchScore) : '—', 'Nejlepší trefa tónu'),
        S(b.bestMptS ? fmt.num(b.bestMptS, 1) + ' s' : '—', 'Nejdelší výdrž'),
        S(b.bestSustainSd ? fmt.num(b.bestSustainSd, 1) + ' c' : '—', 'Nejstabilnější tón'),
        S(b.lowMidi && b.highMidi ? noteName(b.lowMidi) + '–' + noteName(b.highMidi) : '—', 'Rozsah'),
        S((b.weekSessions ?? 0) + ' / 3', 'Tréninky tento týden'));
      const pts = (r.sessions || []).filter((s) => s.exercise === 'S3' && s.score != null).slice(-20).map((s) => s.score);
      spark.replaceChildren(pts.length > 1 ? h('div', { html: `<svg viewBox="0 0 200 48" width="100%" height="56" role="img" aria-label="Trend skóre trefy tónu"><polyline fill="none" stroke="#c9a6e0" stroke-width="2" stroke-linejoin="round" points="${pts.map((v, i) => `${(i / (pts.length - 1)) * 196 + 2},${46 - (v / 100) * 44}`).join(' ')}"/></svg>` }) : h('p', { class: 'note' }, 'Trend se ukáže po pár trénincích trefy tónu.'));
      lastT1 = r.baseline;
    }

    // ---- exercises
    const list = h('div', { class: 'exlist' });
    const paintList = () => list.replaceChildren(...EX.map((x) => {
      const blocked = (x.warm && (!warmedUp || checkin === 'bolí')) || (checkin === 'bolí' && ['S7'].includes(x.id));
      return h('button', { class: 'ex', 'aria-disabled': String(blocked), title: blocked ? (checkin === 'bolí' ? 'Dnes jen jemná cvičení.' : 'Nejdřív se rozezpívej (Rozezpívání).') : '', onclick: () => (blocked ? toast('info', checkin === 'bolí' ? 'Když hlas bolí, dej mu dnes pokoj. Zkus jen jemnou rozcvičku nebo nic.' : 'Test rozsahu se odemkne po rozezpívání.') : run(x)) },
        h('span', { class: 'tag' }, x.tag), h('h3', {}, x.name), h('span', { class: 'muted', style: 'font-size:13px' }, x.goal));
    }));

    function run(x) {
      let target = 57;
      const tgt = x.target ? select(Array.from({ length: 25 }, (_, i) => [String(45 + i), noteName(45 + i)]), String(target), (v) => { target = +v; }, 'Cílový tón') : null;
      const bar = h('i'), left = h('span', { class: 'num muted' }, '');
      const body = h('div', { class: 'stack' }, h('p', {}, x.how), tgt && h('div', { class: 'row' }, h('label', { class: 'field' }, 'Cílový tón', tgt), h('button', { class: 'btn', style: 'align-self:end', onclick: () => playTone(target) }, 'Přehrát tón')),
        h('div', { class: 'recbar' }, bar), left);
      const start = h('button', { class: 'btn rec' }, 'Start');
      const cancel = h('button', { class: 'btn ghost' }, 'Zavřít');
      const wrap = h('div', { class: 'modal' }, h('div', { class: 'card', role: 'dialog', 'aria-modal': 'true', 'aria-label': x.name }, h('h2', {}, x.name), body, h('div', { class: 'row', style: 'justify-content:flex-end' }, cancel, start)));
      document.body.append(wrap); start.focus();
      let tm = null, running = false;
      const close = () => { clearInterval(tm); if (running) call('coach.stop'); wrap.remove(); };
      cancel.onclick = close;
      wrap.addEventListener('keydown', (e) => e.key === 'Escape' && close());
      const stop = async () => {
        clearInterval(tm); running = false; start.disabled = true; start.textContent = 'Vyhodnocuji…';
        const r = await call('coach.stop');
        if (!r.ok) return close();
        const res = r.result;
        if (x.id === 'S1' && res.pass) { warmedUp = true; paintList(); }
        if (x.id === 'T1' && res.ok) lastT1 = res;
        const keys = Object.keys(LABELS).filter((k) => k in res && k !== 'score' && !(k.startsWith('vibrato') && !res.hasVibrato));
        body.replaceChildren(
          !res.ok ? h('div', { class: 'report bad' }, 'Nic použitelného jsem nezachytil. Zkus to blíž k mikrofonu a hlasitěji.') :
            h('div', { class: 'stack' },
              h('div', { class: 'stats' }, ...keys.map((k) => h('div', { class: 'stat' }, h('b', {}, LABELS[k][1](res[k])), h('span', {}, LABELS[k][0])))),
              res.score != null && h('div', { class: 'row' }, h('span', { class: 'badge' }, 'Skóre ' + Math.round(res.score) + ' / 100'), res.tier && h('span', { class: 'badge' }, TIER[res.tier] || res.tier)),
              r.newBests?.length > 0 && h('div', { class: 'report good' }, 'Nový osobní rekord!'),
              h('details', {}, h('summary', { class: 'muted', style: 'cursor:pointer' }, 'Jak se to počítá?'), h('p', { class: 'note', style: 'margin-top:6px' }, 'Tón měřím metodou MPM a hodnotím jen ustálenou část (první 150 ms přeskakuji). Centy = setina půltónu; do ±20 c je skvělé, do ±50 c ještě čisté. Vibrato se počítá z kolísání tónu v pásmu 3–9 Hz.')),
              x.baseline && h('button', { class: 'btn', onclick: async () => { const b = await call('coach.setBaseline'); if (b.ok) toast('info', 'Uloženo jako tvoje výchozí řeč.'); } }, 'Uložit jako výchozí')));
        start.disabled = false; start.textContent = 'Znovu'; start.onclick = begin;
        loadHistory();
      };
      async function begin() {
        const r = await call('coach.start', { exercise: x.id, targetMidi: x.target ? target : undefined });
        if (!r.ok) return;
        running = true; start.textContent = 'Stop'; start.onclick = stop;
        const t0 = performance.now();
        tm = setInterval(() => {
          const t = (performance.now() - t0) / 1000;
          bar.style.width = Math.min(100, (t / x.secs) * 100) + '%';
          left.textContent = x.open ? fmt.num(t, 1) + ' s' : fmt.num(Math.max(0, x.secs - t), 1) + ' s';
          if (t >= x.secs) stop();
        }, 50);
      }
      start.onclick = begin;
    }

    const checkSeg = h('div', { class: 'seg', role: 'group', 'aria-label': 'Jak se dnes cítí hlas' });
    ['svěží', 'OK', 'unavený', 'bolí'].forEach((v) => checkSeg.append(h('button', { 'aria-pressed': 'false', onclick: (e) => {
      checkin = v; [...checkSeg.children].forEach((b) => b.setAttribute('aria-pressed', String(b === e.currentTarget))); paintList();
      if (v === 'bolí') toast('warn', 'Dnes šetři hlas. Bolest při mluvení nebo zpěvu je signál k odpočinku.');
    } }, v)));

    el.append(
      h('div', { class: 'head' }, h('div', {}, h('h1', {}, 'Voice Coach'), h('p', {}, 'Ukazuju čísla, ne body ani maskoty. Lepší jsou 3 kratší tréninky týdně než jeden dlouhý. Pauza je pro hlas taky trénink.')),
        h('div', { class: 'row' }, h('span', { class: 'muted' }, 'Hlas dnes:'), checkSeg)),
      h('div', { class: 'tuner', style: 'margin-bottom:14px' },
        h('div', { class: 'card stack', style: 'align-content:center' }, note, hz, h('div', { class: 'cents', 'aria-hidden': 'true' }, needle), cTxt),
        h('div', { class: 'trace' }, c)),
      h('h2', { style: 'margin:22px 0 12px' }, 'Cvičení'), list,
      h('h2', { style: 'margin:26px 0 12px' }, 'Tvoje rekordy'),
      h('div', { class: 'card stack' }, stats, spark),
      h('p', { class: 'note', style: 'margin-top:16px' }, 'Vzdělávací nástroj, ne zdravotnický prostředek. Když chrapot nebo bolest trvá déle než 2 týdny, zajdi k foniatrovi.'));
    paintList();
    loadHistory();
  },
};
