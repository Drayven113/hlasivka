import { store, call, live, navigate } from './app.js';
import { h, fmt, meter, seg, toast, modal } from './widgets.js';
import { ico } from './icons.js';

// A scene = a use case. It decides which tests the assistant runs, what the user reads/sings, and how the calibrated
// chain is flavoured afterwards. Steps map to the engine's calibration steps (level, silence, reading, sibilance,
// plosives, range); the UI wording changes per scene.
const SPEAK = {
  level: { title: 'Hlasitost', secs: 4, how: 'Mluv normálně, jako s kámošem na Discordu. Mikrofon měj tam, kde ho máš vždycky.', say: 'Ahoj, tady já. Zkouším, jak mi zní mikrofon, a za chvíli to bude znít jako ve studiu.' },
  silence: { title: 'Ticho', secs: 5, how: 'Pět vteřin buď úplně potichu a nehýbej se. Změřím šum místnosti a mikrofonu.', say: 'Psst… jen poslouchám místnost.' },
  reading: { title: 'Čtení', secs: 18, how: 'Přečti nahlas celý text svým normálním hlasem. Z něj poznám barvu tvého hlasu.', say: 'Příliš žluťoučký kůň úpěl ďábelské ódy. Na dvoře stál starý dřevěný vůz a vedle něj spal kocour. Ráno jsme vyrazili autobusem do Prahy, koupili jsme si čerstvé rohlíky a kafe.' },
  sibilance: { title: 'Sykavky', secs: 6, how: 'Přečti větu plnou sykavek, klidně trochu důrazněji.', say: 'Sasanky a šeříky, čtyři sušené švestky a sto čistých stříbrných šišek.' },
  plosives: { title: 'Výbušné hlásky', secs: 5, how: 'Pětkrát rychle za sebou, přímo do mikrofonu.', say: 'pa ta ka · pa ta ka · pa ta ka · pa ta ka · pa ta ka' },
};
const SING = {
  level: { title: 'Rozezpívání', secs: 5, how: 'Zazpívej pár vteřin pohodlně, jak normálně zpíváš. Žádný křik.', say: 'Na-na-na… cokoli, co tě napadne, v pohodlné výšce.' },
  silence: SPEAK.silence,
  reading: { title: 'Delší fráze', secs: 16, how: 'Zazpívej delší frázi, ideálně kus vlastní písničky. Z ní poznám barvu a dynamiku hlasu.', say: 'Klidně svoji písničku. Nebo: „Noc je dlouhá, město spí, já tu zpívám jen pro tebe a pro mě…“' },
  range: { title: 'Nízko a vysoko', secs: 12, how: 'Začni nejnižším pohodlným tónem a plynule vyjeď až k nejvyššímu. Řídit tě bude nápověda.', say: 'Á — z hloubky nahoru (siréna)', cue: true },
  sibilance: { title: 'Sykavky ve zpěvu', secs: 6, how: 'Zazpívej větu se spoustou „s“ a „š“.', say: 'Sníh se snáší, svíčky svítí, šeptám ti to tiše…' },
};
const RAP = {
  level: { title: 'Flow', secs: 5, how: 'Zarapuj pár řádků v normální síle, jak bys nahrával.', say: 'Jedu svůj flow, beat mi buší v hlavě, každej řádek sedí, jako bych to psal pravě.' },
  silence: SPEAK.silence,
  reading: { title: 'Verš', secs: 14, how: 'Zarapuj celý verš. Důraz na konce řádků je vítaný.', say: 'Ráno vstávám, káva, tlačím dál svůj sen, každej den je šance, nevzdám to ani jeden. Studio je můj chrám, mikrofon můj meč, a když spustím slova, zní to jako řeč.' },
  plosives: { title: 'Bé a pé', secs: 5, how: 'Na rapu „P“ a „B“ hodně pumpují. Řekni důrazně:', say: 'Beat, bas, punč, pecka · beat, bas, punč, pecka · beat, bas, punč, pecka' },
  sibilance: SPEAK.sibilance,
};

const SCENES = [
  { id: 'talk', name: 'Mluvení a chat', icon: 'message-circle', c: 'var(--orange)', kind: 'speaking', desc: 'Discord, hry, videa. Čistá a přirozená řeč.', st: SPEAK, steps: ['level', 'silence', 'reading', 'sibilance', 'plosives'],
    tweak: (p) => { p.effects.reverb.on = false; return []; } },
  { id: 'call', name: 'Hovor', icon: 'phone', c: 'var(--sky)', kind: 'speaking', desc: 'Teams, Meet, telefon. Maximální srozumitelnost, žádný šum.', st: SPEAK, steps: ['level', 'silence', 'reading'],
    tweak: (p) => { p.denoise.amount = Math.max(p.denoise.amount, 0.9); p.eq.hpfHz = Math.max(p.eq.hpfHz, 110); p.deesser.on = true; p.effects.reverb.on = false; p.saturation.on = false; return ['Silnější odšumění a dolní propust na 110 Hz, aby tě bylo slyšet i v hlučném hovoru.']; } },
  { id: 'podcast', name: 'Podcast', icon: 'podcast', c: 'var(--violet)', kind: 'speaking', desc: 'Plný, blízký „rádiový“ hlas se stálou hlasitostí.', st: SPEAK, steps: ['level', 'silence', 'reading', 'sibilance', 'plosives'],
    tweak: (p) => { p.eq.lowShelf.freq = 140; p.eq.lowShelf.gainDb = Math.min(p.eq.lowShelf.gainDb + 1.5, 6); p.comp.ratio = Math.min(p.comp.ratio + 0.5, 6); p.output.targetLufs = -16; return ['Přidal jsem 1,5 dB plnosti kolem 140 Hz a trochu víc komprese pro podcastový zvuk.']; } },
  { id: 'stream', name: 'Stream', icon: 'radio', c: 'var(--rose)', kind: 'stream', desc: 'Twitch, YouTube. Hutný hlas, který se neztratí ve hře.', st: SPEAK, steps: ['level', 'silence', 'reading', 'sibilance', 'plosives'],
    tweak: (p) => { p.saturation.on = true; p.saturation.driveDb = 4; p.saturation.mix = 0.3; p.comp.ratio = Math.min(p.comp.ratio * 1.2, 6); return ['Jemná saturace a víc komprese, aby hlas „seděl“ nad hrou.']; } },
  { id: 'sing', name: 'Zpěv', icon: 'music-2', c: 'var(--teal)', kind: 'singing', desc: 'Živý zpěv. Dynamika, vzduch ve výškách, plate dozvuk.', st: SING, steps: ['level', 'silence', 'reading', 'range', 'sibilance'],
    tweak: (p) => { p.effects.reverb.on = true; p.effects.reverb.type = 2; p.effects.reverb.mix = 0.14; p.effects.reverb.sizeS = 1.6; p.comp.ratio = Math.min(p.comp.ratio, 3); p.saturation.on = false; return ['Jemný plate dozvuk (14 %) a mírnější komprese, aby zpěv dýchal.']; } },
  { id: 'rap', name: 'Rap', icon: 'mic-vocal', c: 'var(--lime)', kind: 'stream', desc: 'Úderný, srozumitelný a hustý hlas, který prorazí beat.', st: RAP, steps: ['level', 'silence', 'reading', 'plosives', 'sibilance'],
    tweak: (p) => { p.comp.ratio = Math.min(p.comp.ratio * 1.4, 6); p.comp.attackMs = 5; p.deesser.maxReductionDb = Math.min(p.deesser.maxReductionDb + 3, 20);
      const b = p.eq.bands.reduce((a, x) => (Math.abs(Math.log(x.freq / 3500)) < Math.abs(Math.log(a.freq / 3500)) ? x : a)); b.on = true; b.freq = 3500; b.gainDb = Math.min(b.gainDb + 2, 6); b.q = 1;
      p.saturation.on = true; p.saturation.driveDb = 3; p.saturation.mix = 0.25; p.effects.reverb.on = false;
      return ['Rychlejší a silnější komprese, +2 dB prezence ve 3,5 kHz a silnější de-esser, aby slova prorazila beat.']; } },
  { id: 'studio', name: 'Studio nahrávání', icon: 'disc-3', c: 'var(--blue)', kind: 'singing', desc: 'Nahrávání do DAW. Čistý, přirozený signál s rezervou.', st: SING, steps: ['level', 'silence', 'reading', 'range', 'sibilance'],
    tweak: (p) => { p.comp.ratio = Math.min(p.comp.ratio, 2.2); p.saturation.on = false; p.effects.reverb.on = false; p.denoise.amount = Math.min(p.denoise.amount, 0.5); p.limiter.ceilingDb = -3; p.output.targetLufs = -18;
      return ['Pro nahrávání nechávám zvuk přirozený: jemná komprese, bez dozvuku, limiter na −3 dB jako rezerva pro mix.']; } },
];

export const sceneMeta = (kind, name) => SCENES.find((s) => s.name === name) || SCENES.find((s) => s.kind === kind) || SCENES[0];

export default {
  mount(el) {
    const root = h('div', { class: 'wiz' });
    el.append(root);
    let scene = null, idx = 0, timer = null;
    const lvl = meter();
    live.subs['calib.level'].add((p) => lvl.set(p.peakDb));
    live.subs.meters.add((m) => { if (scene && !timer) lvl.set(m.inputPeakDb); });
    const progress = () => h('div', { class: 'steps', style: '--c:' + scene.c, 'aria-hidden': 'true' }, ...scene.steps.map((_, i) => h('i', { class: i < idx ? 'done' : i === idx ? 'cur' : '' })));
    const sceneOf = (kind, name) => SCENES.find((s) => s.name === name) || SCENES.find((s) => s.kind === kind) || SCENES[0];

    function home() {
      scene = null;
      const list = store.state.profiles.map((p) => {
        const sc = sceneOf(p.kind, p.name), cur = p.id === store.state.currentId;
        return h('div', { class: 'card srow', style: '--c:' + sc.c },
          h('span', { class: 'ic', html: ico(sc.icon, 20) }),
          h('div', {}, h('b', {}, p.name), h('div', { class: 'note' }, cur ? 'Právě aktivní' : p.hasNoiseProfile ? 'Kalibrovaná' : 'Výchozí')),
          h('div', { class: 'row', style: 'gap:6px;flex-wrap:nowrap' },
            !cur && h('button', { class: 'btn small dark', onclick: async () => { const r = await call('profiles.load', { id: p.id }); if (r.ok) { await store.refresh(); toast('info', 'Scéna „' + p.name + '“ je aktivní.'); } } }, 'Použít'),
            h('button', { class: 'btn small ghost', 'aria-label': 'Přejmenovat ' + p.name, html: ico('pencil', 16), onclick: () => rename(p) }),
            store.state.profiles.length > 1 && h('button', { class: 'btn small ghost', 'aria-label': 'Smazat ' + p.name, html: ico('trash-2', 16), onclick: () => del(p) })));
      });
      root.replaceChildren(
        h('div', { class: 'head' }, h('div', {}, h('h1', {}, 'Scény'), h('p', {}, 'Vyber, na co teď mikrofon potřebuješ. Asistent tě provede pár krátkými testy na míru a z výsledku vytvoří novou scénu.'))),
        h('div', { class: 'pick' }, ...SCENES.map((s) => h('button', { class: 'pickc', style: '--c:' + s.c, onclick: () => begin(s) },
          h('span', { class: 'ic', html: ico(s.icon, 26) }), h('b', {}, s.name), h('span', {}, s.desc),
          h('div', { class: 'tests' }, ...s.steps.map((k) => h('i', {}, s.st[k].title)))))),
        h('h2', { style: 'margin:34px 0 14px' }, 'Tvoje scény'),
        h('div', { class: 'slist' }, ...list));
    }
    function rename(p) {
      const inp = h('input', { class: 'input', value: p.name, 'aria-label': 'Název scény' });
      modal('Přejmenovat scénu', h('label', { class: 'field' }, 'Název', inp), [['Zrušit', 'ghost'], ['Uložit', 'primary', async () => {
        if (!inp.value.trim()) return false;
        const r = await call('profiles.rename', { id: p.id, name: inp.value.trim() }); if (r.ok) { await store.refresh(); home(); }
      }]]);
    }
    function del(p) {
      modal('Smazat scénu „' + p.name + '“?', h('p', { class: 'muted' }, 'Scéna i její naučený šum místnosti zmizí. Nejde to vrátit.'), [['Zrušit', 'ghost'], ['Smazat', 'rec', async () => {
        const r = await call('profiles.delete', { id: p.id }); if (r.ok) { await store.refresh(); home(); }
      }]]);
    }

    async function begin(s) {
      const r = await call('calib.begin', { kind: s.kind });
      if (!r.ok) return;
      scene = s; idx = 0; step();
    }
    function step(report) {
      const key = scene.steps[idx], st = scene.st[key];
      const bar = h('i'), time = h('span', { class: 'num muted' }, '');
      const cue = st.cue ? h('div', { class: 'cue', style: '--c:' + scene.c, 'aria-live': 'polite' }, 'Připrav se na nejnižší tón') : null;
      const recBtn = h('button', { class: 'btn rec', onclick: () => record(st, bar, time, recBtn, cue) }, ico('mic', 18), report ? 'Nahrát znovu' : 'Nahrát');
      root.replaceChildren(
        h('div', { class: 'row between' }, h('div', { class: 'row', style: '--c:' + scene.c }, h('span', { class: 'ic', html: ico(scene.icon, 20) }), h('h1', {}, st.title)), h('span', { class: 'muted' }, scene.name + ', krok ' + (idx + 1) + ' z ' + scene.steps.length)),
        progress(),
        h('div', { class: 'stack' },
          h('p', { style: 'font-size:17px' }, st.how),
          h('div', { class: 'say' }, st.say),
          cue,
          h('div', { class: 'card stack' }, h('div', { class: 'row between' }, h('span', { class: 'muted' }, 'Úroveň mikrofonu'), time), lvl,
            h('div', { class: 'recbar', role: 'progressbar', 'aria-label': 'Průběh nahrávání' }, bar)),
          report && h('div', { class: 'report ' + (report.ok ? 'good' : 'bad'), role: 'status' }, report.messageCs),
          h('div', { class: 'row' }, recBtn, h('button', { class: 'btn ghost', onclick: cancel }, 'Zrušit'))));
      recBtn.focus();
    }
    async function record(st, bar, time, btn, cue) {
      btn.disabled = true;
      const r = await call('calib.startStep', { step: scene.steps[idx] });
      if (!r.ok) { btn.disabled = false; return; }
      const t0 = performance.now();
      await new Promise((done) => {
        timer = setInterval(() => {
          const t = (performance.now() - t0) / 1000, f = t / st.secs;
          bar.style.width = Math.min(100, f * 100) + '%';
          time.textContent = fmt.num(Math.max(0, st.secs - t), 1) + ' s';
          if (cue) cue.textContent = f < 0.3 ? 'Nízko… drž nejnižší pohodlný tón' : f < 0.85 ? 'Teď plynule nahoru' : 'Až nahoru, pohodlně';
          if (t >= st.secs) { clearInterval(timer); timer = null; done(); }
        }, 50);
      });
      const s = await call('calib.stopStep');
      if (!s.ok) return step();
      if (!s.report.ok) return step(s.report);
      idx++;
      if (idx < scene.steps.length) step(); else finish();
    }
    async function finish() {
      root.replaceChildren(h('h1', {}, 'Ladím tvůj zvuk…'), h('p', { class: 'muted', style: 'margin-top:8px' }, 'Měřím šum, barvu hlasu, sykavky a dynamiku, přidám nastavení pro „' + scene.name + '“ a výsledek ověřím na tvé nahrávce.'));
      const r = await call('calib.compute');
      if (!r.ok) return home();
      const params = JSON.parse(JSON.stringify(r.params));
      const extra = scene.tweak(params);
      store.edit((p) => Object.assign(p, params));
      const name = h('input', { class: 'input', value: scene.name, 'aria-label': 'Název scény' });
      const ab = seg([[false, 'S Hlasivkou'], [true, 'Původní']], false, (v) => call('setBypass', { on: v }), 'Porovnat');
      root.replaceChildren(
        h('div', { class: 'row', style: '--c:' + scene.c }, h('span', { class: 'ic', html: ico('check', 22) }), h('h1', {}, 'Scéna je připravená')), progress(),
        h('div', { class: 'stack' },
          h('div', { class: 'explain' }, ...r.explanation.map((t) => h('p', {}, t)), ...extra.map((t) => h('p', { class: 'tw' }, t))),
          h('div', { class: 'card stack' }, h('h3', {}, 'Poslechni si rozdíl'),
            h('p', { class: 'muted' }, 'Nové nastavení už běží naživo. Přepínej, nebo si udělej nahrávku před a po v Testu zvuku.'),
            h('div', { class: 'row' }, ab, h('button', { class: 'btn', onclick: () => navigate('test') }, ico('flask-conical', 18), 'Otevřít Test zvuku'))),
          h('div', { class: 'card stack' }, h('h3', {}, 'Uložit scénu'), h('label', { class: 'field' }, 'Název', name),
            h('div', { class: 'row' },
              h('button', { class: 'btn primary', onclick: async () => {
                if (!name.value.trim()) return name.focus();
                const a = await call('calib.apply', { name: name.value.trim(), kind: scene.kind, params });
                if (a.ok) { call('setBypass', { on: false }); await store.refresh(); toast('info', 'Scéna „' + name.value.trim() + '“ je uložená a aktivní.'); home(); }
              } }, ico('save', 18), 'Uložit a používat'),
              h('button', { class: 'btn ghost', onclick: () => begin(scene) }, ico('rotate-ccw', 18), 'Zkusit znovu')))));
    }
    async function cancel() { clearInterval(timer); timer = null; await call('calib.cancel'); await store.refresh(); home(); }

    addEventListener('hlas:newscene', () => { if (!timer) { call('calib.cancel'); home(); } });
    store.on((w) => { if (w === 'state' && !scene) home(); });
    home();
  },
};
