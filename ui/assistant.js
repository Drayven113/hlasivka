import { store, call, live, navigate } from './app.js';
import { h, fmt, fader, meter, seg, toast } from './widgets.js';

const KINDS = [
  ['speaking', 'Mluvení', 'Discord, hovory, videa. Čistá a srozumitelná řeč.'],
  ['singing', 'Zpěv', 'Tvoje písničky. Víc dynamiky, vzduch ve výškách, test rozsahu.'],
  ['stream', 'Stream', 'Hutný „rádiový“ hlas se stálou hlasitostí.'],
];
const STEPS = {
  level: { title: 'Hlasitost', secs: 4, how: 'Mluv normálně, jako bys mluvil s kámošem na Discordu. Drž mikrofon tam, kde ho máš obvykle.', say: 'Ahoj, tady Filip. Teď zkouším, jak mi zní mikrofon, a za chvíli to bude znít jako ve studiu.' },
  silence: { title: 'Ticho', secs: 5, how: 'Pět vteřin buď úplně potichu a nehýbej se. Změřím šum místnosti a mikrofonu.', say: '(ticho)' },
  reading: { title: 'Čtení', secs: 20, how: 'Přečti nahlas celý text svým normálním hlasem. Z něj poznám barvu tvého hlasu.', say: 'Příliš žluťoučký kůň úpěl ďábelské ódy. Na dvoře stál starý dřevěný vůz a vedle něj spal kocour. Ráno jsme vyrazili autobusem do Prahy, koupili jsme si čerstvé rohlíky a kafe. Řekl jsem si, že letos konečně natočím vlastní písničku, i když mi to zabere celé léto.' },
  sibilance: { title: 'Sykavky', secs: 6, how: 'Přečti větu plnou sykavek, klidně trochu důrazněji.', say: 'Sasanky a šeříky, čtyři sušené švestky a sto čistých stříbrných šišek.' },
  plosives: { title: 'Výbušné hlásky', secs: 5, how: 'Řekni pětkrát rychle za sebou „pa ta ka“, normálně, ne do strany od mikrofonu.', say: 'pa ta ka · pa ta ka · pa ta ka · pa ta ka · pa ta ka' },
  range: { title: 'Rozsah', secs: 10, how: 'Zpívej „á“ od nejnižšího pohodlného tónu plynule nahoru k nejvyššímu pohodlnému. Nic nenuť, žádný křik.', say: 'Á —  z hloubky nahoru (siréna)' },
};

export default {
  mount(el) {
    const wrap = h('div', { class: 'wiz' });
    el.append(wrap);
    let kind = 'speaking', steps = [], idx = -1, timer = null;
    const lvl = meter();
    live.subs['calib.level'].add((p) => lvl.set(p.peakDb));
    live.subs.meters.add((m) => { if (idx >= 0 && !timer) lvl.set(m.inputPeakDb); });

    const progress = () => h('div', { class: 'steps', 'aria-hidden': 'true' }, ...steps.map((_, i) => h('i', { class: i < idx ? 'done' : i === idx ? 'cur' : '' })));

    function intro() {
      idx = -1;
      const kinds = h('div', { class: 'kinds', role: 'group', 'aria-label': 'Typ profilu' });
      const paint = () => [...kinds.children].forEach((b, i) => b.setAttribute('aria-pressed', String(KINDS[i][0] === kind)));
      KINDS.forEach(([k, t, d]) => kinds.append(h('button', { class: 'kind', onclick: () => { kind = k; paint(); } }, h('b', {}, t), h('span', {}, d))));
      paint();
      const mac = store.params.macro;
      wrap.replaceChildren(
        h('div', { class: 'head' }, h('div', {}, h('h1', {}, 'Asistent'), h('p', {}, 'Za zhruba 3 minuty změřím tvůj mikrofon, místnost a hlas a nastavím celý řetězec: zesílení, gate, odšumění, EQ, de-esser i kompresi. Na konci ti řeknu, co jsem udělal a proč.'))),
        h('div', { class: 'stack' },
          h('h2', {}, 'Pro co ladíme?'), kinds,
          h('div', { class: 'card stack' },
            h('h3', {}, 'Jak výrazně'),
            h('p', { class: 'muted' }, 'Tvar = jak moc přiblížit barvu hlasu cílové křivce. Intenzita = jak silně vyrovnat hlasitost. Obojí jde později doladit.'),
            h('div', { class: 'grid', style: 'grid-template-columns:repeat(auto-fit,minmax(220px,1fr))' },
              fader({ label: 'Tvar (Shape)', min: 0, max: 1, step: 0.01, value: mac.shape, def: 0.7, format: fmt.pct, onInput: (v) => store.edit((p) => { p.macro.shape = v; }) }),
              fader({ label: 'Intenzita', min: 0, max: 1, step: 0.01, value: mac.intensity, def: 0.5, format: fmt.pct, onInput: (v) => store.edit((p) => { p.macro.intensity = v; }) }))),
          h('div', { class: 'card stack' }, h('h3', {}, 'Než začneš'),
            h('ol', { class: 'guide' }, h('li', {}, 'Mikrofon měj tam, kde ho používáš normálně (vzdálenost dělá hodně).'), h('li', {}, 'Vypni hudbu a notifikace. Ventilátor PC klidně nech, ten odstraním.'), h('li', {}, 'Mluv přirozeně, nehraj to. Kalibrace měří syrový vstup, ne už upravený zvuk.'))),
          h('div', { class: 'row' }, h('button', { class: 'btn primary', onclick: begin }, 'Začít test'), h('span', { class: 'muted' }, 'Kdykoli můžeš přestat.'))));
    }

    async function begin() {
      await new Promise((r) => setTimeout(r, 40)); // let the debounced macro edit reach the engine first
      const r = await call('calib.begin', { kind });
      if (!r.ok) return;
      steps = r.steps; idx = 0; step();
    }

    function step(report) {
      const key = steps[idx], s = STEPS[key] || { title: key, secs: 5, how: '', say: '' };
      const bar = h('i'), time = h('span', { class: 'num muted' }, '');
      const recBtn = h('button', { class: 'btn rec', onclick: () => record(s, bar, time, recBtn) }, report ? 'Nahrát znovu' : 'Nahrát');
      wrap.replaceChildren(
        h('div', { class: 'row between' }, h('h1', {}, s.title), h('span', { class: 'muted' }, 'Krok ' + (idx + 1) + ' z ' + steps.length)),
        progress(),
        h('div', { class: 'stack' },
          h('p', { style: 'font-size:16px' }, s.how),
          h('div', { class: 'say' }, s.say),
          h('div', { class: 'card stack' },
            h('div', { class: 'row between' }, h('span', { class: 'muted' }, 'Úroveň mikrofonu'), time),
            lvl,
            h('div', { class: 'recbar', role: 'progressbar', 'aria-label': 'Průběh nahrávání' }, bar)),
          report && h('div', { class: 'report ' + (report.ok ? 'good' : 'bad'), role: 'status' }, report.messageCs),
          h('div', { class: 'row' }, recBtn, h('button', { class: 'btn ghost', onclick: cancel }, 'Zrušit'))));
      recBtn.focus();
    }

    async function record(s, bar, time, btn) {
      btn.disabled = true;
      const r = await call('calib.startStep', { step: steps[idx] });
      if (!r.ok) { btn.disabled = false; return; }
      const t0 = performance.now();
      await new Promise((done) => {
        timer = setInterval(() => {
          const t = (performance.now() - t0) / 1000;
          bar.style.width = Math.min(100, (t / s.secs) * 100) + '%';
          time.textContent = fmt.num(Math.max(0, s.secs - t), 1) + ' s';
          if (t >= s.secs) { clearInterval(timer); timer = null; done(); }
        }, 50);
      });
      const st = await call('calib.stopStep');
      if (!st.ok) return step();
      if (!st.report.ok) return step(st.report);
      idx++;
      if (idx < steps.length) step(); else finish();
    }

    async function finish() {
      wrap.replaceChildren(h('h1', {}, 'Počítám nastavení…'), h('p', { class: 'muted', style: 'margin-top:8px' }, 'Měřím šum, barvu hlasu, sykavky a dynamiku a pak výsledek ověřím na tvé nahrávce.'));
      const r = await call('calib.compute');
      if (!r.ok) return intro();
      store.edit((p) => Object.assign(p, r.params)); // live preview of the result
      const name = h('input', { class: 'input', value: { speaking: 'Mluvení', singing: 'Zpěv', stream: 'Stream' }[kind] + ' (kalibrace)', 'aria-label': 'Název profilu' });
      const ab = seg([[false, 'S Hlasivkou'], [true, 'Původní']], false, (v) => call('setBypass', { on: v }), 'Porovnat');
      wrap.replaceChildren(
        h('h1', {}, 'Hotovo. Takhle jsem tě nastavil:'), progress(),
        h('div', { class: 'stack' },
          h('div', { class: 'explain' }, ...r.explanation.map((t) => h('p', {}, t))),
          h('div', { class: 'card stack' }, h('h3', {}, 'Poslechni si rozdíl'), h('p', { class: 'muted' }, 'Zapni si odposlech v Nastavení (se sluchátky) a přepínej. Nové nastavení už běží naživo.'), ab),
          h('div', { class: 'card stack' }, h('h3', {}, 'Uložit jako profil'), h('label', { class: 'field' }, 'Název', name),
            h('div', { class: 'row' },
              h('button', { class: 'btn primary', onclick: async () => {
                if (!name.value.trim()) return name.focus();
                const a = await call('calib.apply', { name: name.value.trim(), kind });
                if (a.ok) { call('setBypass', { on: false }); await store.refresh(); toast('info', 'Profil „' + name.value.trim() + '“ uložen a aktivní.'); navigate('studio'); intro(); }
              } }, 'Uložit a používat'),
              h('button', { class: 'btn ghost', onclick: intro }, 'Zkusit znovu')))));
    }

    async function cancel() { clearInterval(timer); timer = null; await call('calib.cancel'); await store.refresh(); intro(); }

    intro();
  },
};
