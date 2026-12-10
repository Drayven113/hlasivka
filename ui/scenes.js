import { store, call, live, navigate, loadScene } from './app.js';
import { h, fmt, meter, seg, toggle, toast, modal } from './widgets.js';
import { ico } from './icons.js';
import { t } from './i18n.js';

// A scene = a use case. It decides which tests the assistant runs, what the user reads/sings, and how the calibrated
// chain is flavoured afterwards. Steps map to the engine's calibration steps (level, silence, reading, sibilance,
// plosives, range); the wording changes per scene. "Quick" runs only silence + reading (about 25 s, no warm-up).
const SPEAK = {
  level: { title: t('Hlasitost', 'Level'), secs: 4, how: t('Mluv normálně, jako s kámošem na Discordu. Mikrofon měj tam, kde ho máš vždycky.', 'Talk normally, like with a friend on Discord. Keep the mic where it always is.'),
    say: t('Ahoj, tady já. Zkouším, jak mi zní mikrofon, a za chvíli to bude znít jako ve studiu.', 'Hey, it\'s me. I\'m testing how my mic sounds, and in a moment it will sound like a studio.') },
  silence: { title: t('Ticho', 'Silence'), secs: 5, how: t('Pět vteřin buď úplně potichu a nehýbej se. Změřím šum místnosti a mikrofonu.', 'Stay completely quiet for five seconds. I\'ll measure the room and mic noise.'), say: t('Psst… jen poslouchám místnost.', 'Shh… just listening to the room.') },
  reading: { title: t('Čtení', 'Reading'), secs: 18, how: t('Přečti nahlas celý text svým normálním hlasem. Z něj poznám barvu tvého hlasu.', 'Read the whole text aloud in your normal voice. It tells me the colour of your voice.'),
    say: t('Příliš žluťoučký kůň úpěl ďábelské ódy. Na dvoře stál starý dřevěný vůz a vedle něj spal kocour. Ráno jsme vyrazili autobusem do Prahy, koupili jsme si čerstvé rohlíky a kafe.',
      'The quick brown fox jumps over the lazy dog. An old wooden cart stood in the yard and a cat slept next to it. In the morning we took the bus into town and grabbed fresh bread and coffee.') },
  sibilance: { title: t('Sykavky', 'Sibilance'), secs: 6, how: t('Přečti větu plnou sykavek, klidně trochu důrazněji.', 'Read a line full of s sounds, a little stronger than usual.'),
    say: t('Sasanky a šeříky, čtyři sušené švestky a sto čistých stříbrných šišek.', 'She sells sixty silver seashells, so surely she sees the sea sparkle.') },
  plosives: { title: t('Výbušné hlásky', 'Plosives'), secs: 5, how: t('Pětkrát rychle za sebou, přímo do mikrofonu.', 'Five times quickly, straight into the mic.'), say: 'pa ta ka · pa ta ka · pa ta ka · pa ta ka · pa ta ka' },
};
const SING = {
  level: { title: t('Rozezpívání', 'Warm-up'), secs: 5, how: t('Zazpívej pár vteřin pohodlně, jak normálně zpíváš. Žádný křik.', 'Sing comfortably for a few seconds, the way you normally sing. No shouting.'), say: t('Na-na-na… cokoli, co tě napadne, v pohodlné výšce.', 'Na-na-na… anything, at a comfortable pitch.') },
  silence: SPEAK.silence,
  reading: { title: t('Delší fráze', 'Longer phrase'), secs: 16, how: t('Zazpívej delší frázi, ideálně kus vlastní písničky. Z ní poznám barvu a dynamiku hlasu.', 'Sing a longer phrase, ideally a part of your own song. It tells me your colour and dynamics.'),
    say: t('Klidně svoji písničku. Nebo: „Noc je dlouhá, město spí, já tu zpívám jen pro tebe a pro mě…“', 'Your own song is perfect. Or: "The night is long, the city sleeps, I\'m singing just for you and me…"') },
  range: { title: t('Nízko a vysoko', 'Low and high'), secs: 12, how: t('Začni nejnižším pohodlným tónem a plynule vyjeď až k nejvyššímu. Řídit tě bude nápověda.', 'Start on your lowest comfortable note and glide up to your highest. The cue guides you.'), say: t('Á — z hloubky nahoru (siréna)', 'Ahh — from low to high (siren)'), cue: true },
  sibilance: { title: t('Sykavky ve zpěvu', 'Sung sibilance'), secs: 6, how: t('Zazpívej větu se spoustou „s“ a „š“.', 'Sing a line with lots of "s" and "sh".'), say: t('Sníh se snáší, svíčky svítí, šeptám ti to tiše…', 'Snow is softly settling, shining silver in the sky…') },
};
const RAP = {
  level: { title: 'Flow', secs: 5, how: t('Zarapuj pár řádků v normální síle, jak bys nahrával.', 'Rap a few lines at normal strength, like you\'re recording.'), say: t('Jedu svůj flow, beat mi buší v hlavě, každej řádek sedí, jako bych to psal pravě.', 'Riding my flow, the beat is in my head, every single line lands exactly like I said.') },
  silence: SPEAK.silence,
  reading: { title: t('Verš', 'Verse'), secs: 14, how: t('Zarapuj celý verš. Důraz na konce řádků je vítaný.', 'Rap a whole verse. Hitting the line endings hard is welcome.'),
    say: t('Ráno vstávám, káva, tlačím dál svůj sen, každej den je šance, nevzdám to ani jeden. Studio je můj chrám, mikrofon můj meč, a když spustím slova, zní to jako řeč.',
      'Wake up, coffee, chasing my dream, every day\'s a chance, nothing\'s as hard as it seems. The studio\'s my temple, the mic is my sword, and when the words drop, every bar hits the board.') },
  plosives: { title: t('Bé a pé', 'B and P'), secs: 5, how: t('Na rapu „P“ a „B“ hodně pumpují. Řekni důrazně:', 'In rap, P and B pop a lot. Say it hard:'), say: t('Beat, bas, punč, pecka · beat, bas, punč, pecka · beat, bas, punč, pecka', 'Beat, bass, punch, pop · beat, bass, punch, pop · beat, bass, punch, pop') },
  sibilance: SPEAK.sibilance,
};

const BEAT = {
  level: { title: t('Kopák a virbl', 'Kick and snare'), secs: 5, how: t('Dej pár úderů naplno, tak jak hraješ: kopák (b), virbl (pf), hajtka (ts). Mikrofon drž tak, jak ho budeš držet při hraní.', 'Play a few full hits the way you perform: kick (b), snare (pf), hi-hat (ts). Hold the mic the way you will while performing.'), say: 'b · ts · pf · ts · b · b · pf · ts' },
  silence: SPEAK.silence,
  reading: { title: t('Rytmus', 'Groove'), secs: 12, how: t('Zahraj rytmus naplno, klidně s basem a zvuky navíc. Pauzy mezi údery nevadí, počítám aktivitu.', 'Play a groove and go all out, bass and extra sounds welcome. Gaps between hits are fine, I count activity.'), say: 'b ts pf ts · b b pf ts · b ts pf ts · b b pf (bass)' },
};

const off = (p) => { p.effects.autotune.on = false; p.effects.harmonizer.on = false; p.effects.pitch.on = false; p.effects.voiceFx.type = 0; };
const SCENES = [
  { id: 'talk', name: t('Mluvení a chat', 'Talking & chat'), icon: 'message-circle', c: 'var(--orange)', kind: 'speaking', desc: t('Discord, hry, videa. Čistá a přirozená řeč.', 'Discord, games, videos. Clean, natural speech.'), st: SPEAK, steps: ['level', 'silence', 'reading', 'sibilance', 'plosives'],
    tweak: (p) => { off(p); p.effects.reverb.on = false; p.leveler.on = true; return []; } },
  { id: 'call', name: t('Hovor', 'Call'), icon: 'phone', c: 'var(--sky)', kind: 'speaking', desc: t('Teams, Meet, telefon. Maximální srozumitelnost, žádný šum.', 'Teams, Meet, phone. Maximum clarity, no noise.'), st: SPEAK, steps: ['level', 'silence', 'reading'],
    tweak: (p) => { off(p); p.denoise.amount = Math.max(p.denoise.amount, 0.9); p.eq.hpfHz = Math.max(p.eq.hpfHz, 110); p.deesser.on = true; p.effects.reverb.on = false; p.saturation.on = false; p.leveler.on = true;
      return [t('Silnější odšumění a dolní propust na 110 Hz, aby tě bylo slyšet i v hlučném hovoru.', 'Stronger noise removal and a 110 Hz low cut so you\'re clear even in a noisy call.')]; } },
  { id: 'podcast', name: 'Podcast', icon: 'podcast', c: 'var(--violet)', kind: 'speaking', desc: t('Plný, blízký „rádiový“ hlas se stálou hlasitostí.', 'A full, close "radio" voice at a steady level.'), st: SPEAK, steps: ['level', 'silence', 'reading', 'sibilance', 'plosives'],
    tweak: (p) => { off(p); p.eq.lowShelf.freq = 140; p.eq.lowShelf.gainDb = Math.min(p.eq.lowShelf.gainDb + 1.5, 6); p.comp.ratio = Math.min(p.comp.ratio + 0.5, 6); p.output.targetLufs = -16; p.leveler.on = true;
      return [t('Přidal jsem 1,5 dB plnosti kolem 140 Hz a trochu víc komprese pro podcastový zvuk.', 'Added 1.5 dB of body around 140 Hz and a bit more compression for a podcast sound.')]; } },
  { id: 'stream', name: 'Stream', icon: 'radio', c: 'var(--rose)', kind: 'stream', desc: t('Twitch, YouTube. Hutný hlas, který se neztratí ve hře.', 'Twitch, YouTube. A dense voice that cuts through the game.'), st: SPEAK, steps: ['level', 'silence', 'reading', 'sibilance', 'plosives'],
    tweak: (p) => { off(p); p.saturation.on = true; p.saturation.driveDb = 4; p.saturation.mix = 0.3; p.comp.ratio = Math.min(p.comp.ratio * 1.2, 6); p.leveler.on = true;
      return [t('Jemná saturace a víc komprese, aby hlas „seděl“ nad hrou.', 'Gentle saturation and more compression so your voice sits on top of the game.')]; } },
  { id: 'sing', name: t('Zpěv', 'Singing'), icon: 'music-2', c: 'var(--teal)', kind: 'singing', desc: t('Živý zpěv. Dynamika, vzduch ve výškách, plate dozvuk.', 'Live singing. Dynamics, air in the highs, a plate reverb.'), st: SING, steps: ['level', 'silence', 'reading', 'range', 'sibilance'],
    tweak: (p) => { off(p); p.effects.reverb.on = true; p.effects.reverb.type = 2; p.effects.reverb.mix = 0.14; p.effects.reverb.sizeS = 1.6; p.comp.ratio = Math.min(p.comp.ratio, 3); p.saturation.on = false; p.leveler.on = false;
      return [t('Jemný plate dozvuk (14 %) a mírnější komprese, aby zpěv dýchal.', 'A soft plate reverb (14 %) and gentler compression so the vocal breathes.')]; } },
  { id: 'rap', name: 'Rap', icon: 'mic-vocal', c: 'var(--lime)', kind: 'stream', desc: t('Úderný, srozumitelný a hustý hlas, který prorazí beat.', 'Punchy, clear and dense, cuts through the beat.'), st: RAP, steps: ['level', 'silence', 'reading', 'plosives', 'sibilance'],
    tweak: (p) => { off(p); p.comp.ratio = Math.min(p.comp.ratio * 1.4, 6); p.comp.attackMs = 5; p.deesser.maxReductionDb = Math.min(p.deesser.maxReductionDb + 3, 20);
      const b = p.eq.bands.reduce((a, x) => (Math.abs(Math.log(x.freq / 3500)) < Math.abs(Math.log(a.freq / 3500)) ? x : a)); b.on = true; b.freq = 3500; b.gainDb = Math.min(b.gainDb + 2, 6); b.q = 1;
      p.saturation.on = true; p.saturation.driveDb = 3; p.saturation.mix = 0.25; p.effects.reverb.on = false;
      return [t('Rychlejší a silnější komprese, +2 dB prezence ve 3,5 kHz a silnější de-esser, aby slova prorazila beat.', 'Faster, harder compression, +2 dB presence at 3.5 kHz and a stronger de-esser so the words punch through.')]; } },
  { id: 'beatbox', name: 'Beatbox', icon: 'drum', c: 'var(--amber)', kind: 'stream', desc: t('Kopák, virbl a bas bez osekání. Žádné odšumění, které by zvuky sežralo.', 'Kick, snare and bass uncut. No noise removal that would eat the sounds.'), st: BEAT, steps: ['level', 'silence', 'reading'],
    tweak: (p) => { off(p); p.denoise.on = false; p.deplosive.on = false; p.gate.on = false; p.leveler.on = false; p.eq.hpfHz = 40; p.eq.lowShelf.freq = 70; p.eq.lowShelf.gainDb = 3;
      const band = (hz) => p.eq.bands.reduce((a, x) => (Math.abs(Math.log(x.freq / hz)) < Math.abs(Math.log(a.freq / hz)) ? x : a));
      const mud = band(200); mud.on = true; mud.freq = 180; mud.gainDb = -2.5; mud.q = 1.2;
      const snare = band(2500); if (snare !== mud) { snare.on = true; snare.freq = 2500; snare.gainDb = 2; snare.q = 1.2; }
      p.eq.highShelf.freq = 10000; p.eq.highShelf.gainDb = 2.5;
      p.deesser.maxReductionDb = Math.min(p.deesser.maxReductionDb, 4); p.comp.ratio = 3; p.comp.attackMs = 20; p.comp.releaseMs = 80; p.saturation.on = true; p.saturation.driveDb = 3; p.saturation.mix = 0.2; p.limiter.ceilingDb = -1; p.limiter.releaseMs = 40; p.effects.reverb.on = false;
      return [t('Pro beatbox je odšumění, gate i de-plosive vypnuté (jinak by mazaly kopák a virbl), basy jdou skoro až dolů (filtr 40 Hz proti dunění) s +3 dB kolem 70 Hz pro váhu kopáku, −2,5 dB kolem 180 Hz proti zablácení od mikrofonu, +2 dB v 2,5 kHz pro virbl a +2,5 dB v 10 kHz pro hajtku. Komprese 3:1 s pomalejším náběhem (20 ms) nechá projít úder a limiter se rychle uvolňuje.', 'For beatbox, noise removal, gate and de-plosive are off (they would erase kicks and snares), the low end goes nearly all the way down (40 Hz filter against rumble) with +3 dB around 70 Hz for kick weight, −2.5 dB around 180 Hz against mic mud, +2 dB at 2.5 kHz for the snare and +2.5 dB at 10 kHz for hats. 3:1 compression with a slower attack (20 ms) lets the hit through, and the limiter releases fast.')]; } },
  { id: 'studio', name: t('Studio (čistý hlas)', 'Studio (clean vocal)'), icon: 'disc-3', c: 'var(--blue)', kind: 'singing', desc: t('Pro nahrávání do FL Studia a jiných DAW. Čistý studiový hlas bez efektů, efekty si dáš v mixu.', 'For recording into FL Studio and other DAWs. A clean studio vocal with no effects, add them in your mix.'), st: SING, steps: ['level', 'silence', 'reading', 'range', 'sibilance'],
    tweak: (p) => { off(p); p.comp.ratio = Math.min(p.comp.ratio, 2.2); p.saturation.on = false; p.effects.reverb.on = false; p.denoise.amount = Math.min(p.denoise.amount, 0.55); p.denoise.spectralReductionDb = Math.min(p.denoise.spectralReductionDb, 9); p.limiter.ceilingDb = -3; p.output.targetLufs = -18; p.leveler.on = false;
      return [t('Pro nahrávání nechávám zvuk přirozený: jemné odšumění i komprese, žádné efekty, limiter na −3 dB jako rezerva pro mix.', 'For recording I keep it natural: gentle noise removal and compression, no effects, the limiter at −3 dB as headroom for the mix.')]; } },
];

export const sceneMeta = (kind, name) => SCENES.find((s) => s.name === name) || SCENES.find((s) => s.kind === kind) || SCENES[0];

// Effects a scene can carry, switchable before saving (e.g. singing with or without autotune).
const FX_TOGGLES = [
  ['autotune', 'Autotune', (p) => p.effects.autotune.on, (p, v) => { p.effects.autotune.on = v; }],
  ['harm', t('Harmonizér', 'Harmonizer'), (p) => p.effects.harmonizer.on, (p, v) => { p.effects.harmonizer.on = v; if (v) p.effects.autotune.on = true; }],
  ['reverb', t('Dozvuk', 'Reverb'), (p) => p.effects.reverb.on, (p, v) => { p.effects.reverb.on = v; }],
  ['sat', t('Saturace (teplo)', 'Saturation (warmth)'), (p) => p.saturation.on, (p, v) => { p.saturation.on = v; }],
  ['lev', t('Hlas na dálku', 'Distance voice'), (p) => p.leveler.on, (p, v) => { p.leveler.on = v; }],
];

// Scene maker: describe the sound in words; known words map to concrete chain changes (no cloud, no guessing).
const MAKER = [
  [/hlubok|deep|bass|basov|plný|full|warm|tepl/i, t('víc basů a plnosti', 'more low end and body'), (p) => { p.eq.lowShelf.freq = 140; p.eq.lowShelf.gainDb = Math.min(6, p.eq.lowShelf.gainDb + 2.5); }],
  [/jasn|bright|crisp|ostr|clear|srozum/i, t('jasnější výšky', 'brighter highs'), (p) => { p.eq.highShelf.freq = 8000; p.eq.highShelf.gainDb = Math.min(6, p.eq.highShelf.gainDb + 2.5); }],
  [/rádi|radio|podcast|broadcast/i, t('rádiová komprese', 'radio compression'), (p) => { p.comp.ratio = Math.max(p.comp.ratio, 4); p.comp.makeupDb = Math.max(p.comp.makeupDb, 5); p.leveler.on = true; }],
  [/hluč|noisy|noise|šum|fan|větr|klávesn|keyboard/i, t('silné odšumění', 'strong noise removal'), (p) => { p.denoise.amount = 0.95; p.denoise.spectralReductionDb = 18; p.gate.rangeDb = 35; }],
  [/přiroz|natural|čist|clean|studio|daw|fl/i, t('přirozený čistý zvuk bez efektů', 'natural clean sound, no effects'), (p) => { off(p); p.effects.reverb.on = false; p.denoise.amount = Math.min(p.denoise.amount, 0.55); p.comp.ratio = Math.min(p.comp.ratio, 2.5); }],
  [/autotun|tune|t-pain/i, 'autotune', (p) => { p.effects.autotune.on = true; p.effects.autotune.retuneMs = 25; }],
  [/robot/i, t('robotický autotune', 'robotic autotune'), (p) => { p.effects.autotune.on = true; p.effects.autotune.retuneMs = 0; }],
  [/zpěv|zpív|sing|vocal|hall|ozvěn|echo|prostor|space|reverb/i, t('prostor (dozvuk)', 'space (reverb)'), (p) => { p.effects.reverb.on = true; p.effects.reverb.type = /hall|sál|ozvěn|echo/i.test(maker.value) ? 1 : 2; p.effects.reverb.mix = 0.18; }],
  [/daleko|far|distance|opřen|lean|pohyb|move/i, t('vyrovnání hlasu na dálku', 'distance levelling'), (p) => { p.leveler.on = true; p.leveler.maxGainDb = 15; }],
  [/agres|punch|úder|rap|hustý|dense|loud|hlasit/i, t('úderná komprese', 'punchy compression'), (p) => { p.comp.ratio = Math.max(p.comp.ratio, 4.5); p.comp.attackMs = 5; p.saturation.on = true; p.saturation.driveDb = 4; p.saturation.mix = 0.3; }],
  [/jemn|soft|smooth|asmr|tich|quiet|calm|klid/i, t('jemný hladký zvuk', 'soft smooth sound'), (p) => { p.deesser.maxReductionDb = Math.max(p.deesser.maxReductionDb, 10); p.eq.highShelf.gainDb = Math.max(-6, p.eq.highShelf.gainDb - 1.5); p.comp.ratio = Math.min(p.comp.ratio, 3); }],
];
let maker = { value: '' };

export default {
  mount(el) {
    const root = h('div', { class: 'wiz' });
    el.append(root);
    let scene = null, idx = 0, timer = null, quick = false;
    const lvl = meter();
    live.subs['calib.level'].add((p) => lvl.set(p.peakDb));
    live.subs.meters.add((m) => { if (scene && !timer) lvl.set(m.inputPeakDb); });
    const steps = () => (quick ? ['silence', 'reading'] : scene.steps);
    const progress = () => h('div', { class: 'steps', style: '--c:' + scene.c, 'aria-hidden': 'true' }, ...steps().map((_, i) => h('i', { class: i < idx ? 'done' : i === idx ? 'cur' : '' })));
    const sceneOf = (kind, name) => SCENES.find((s) => s.name === name) || SCENES.find((s) => s.kind === kind) || SCENES[0];

    function makerCard() {
      maker = h('textarea', { class: 'input', rows: 2, style: 'width:100%;padding:12px 14px;resize:vertical;font-weight:600',
        placeholder: t('Např. „hluboký rádiový hlas, v pokoji je hlučno a občas se opřu dál od mikrofonu“', 'E.g. "a deep radio voice, my room is noisy and I sometimes lean back from the mic"'), 'aria-label': t('Popis zvuku', 'Describe the sound') });
      const hits = h('div', { class: 'tests', style: 'display:flex;gap:6px;flex-wrap:wrap' });
      const name = h('input', { class: 'input', placeholder: t('Název scény', 'Scene name'), 'aria-label': t('Název scény', 'Scene name') });
      const paint = () => {
        const found = MAKER.filter(([re]) => re.test(maker.value));
        hits.replaceChildren(...(found.length ? found.map(([, label]) => h('i', { style: 'font-style:normal;font-size:12px;font-weight:700;padding:4px 10px;border-radius:99px;background:var(--lav);color:var(--blue)' }, label))
          : [h('span', { class: 'note' }, t('Piš, co chceš slyšet: hluboký, jasný, rádio, hlučno, přirozený, autotune, dozvuk, daleko od mikrofonu…', 'Type what you want to hear: deep, bright, radio, noisy, natural, autotune, reverb, far from the mic…'))]));
        return found;
      };
      maker.addEventListener('input', paint);
      const chips = [t('hluboký rádiový hlas', 'deep radio voice'), t('čistý přirozený do DAW', 'clean natural for my DAW'), t('hlučný pokoj', 'noisy room'), t('zpěv s autotune', 'singing with autotune'), t('jemné ASMR', 'soft ASMR')]
        .map((c) => h('button', { class: 'btn small', onclick: () => { maker.value = (maker.value ? maker.value + ', ' : '') + c; paint(); } }, '+ ' + c));
      const build = async () => {
        const found = paint();
        if (!found.length) return toast('warn', t('Nerozpoznal jsem žádné přání, zkus jiná slova.', 'No wishes recognised, try other words.'));
        store.edit((p) => found.forEach(([, , fn]) => fn(p)));
        const n = name.value.trim() || t('Moje scéna', 'My scene');
        const r = await call('profiles.saveAs', { name: n, kind: /zpěv|sing|vocal/i.test(maker.value) ? 'singing' : 'speaking' });
        if (r.ok) { await store.refresh(); toast('info', t('Scéna „', 'Scene "') + n + t('“ je hotová a běží. Doladit ji můžeš ve Studiu.', '" is ready and live. Fine-tune it in the Studio.')); home(); }
      };
      paint();
      return h('div', { class: 'card stack', style: 'margin-top:28px;--c:var(--violet)' },
        h('div', { class: 'row' }, h('span', { class: 'ic', html: ico('wand', 20) }), h('div', {}, h('h2', {}, 'Scene maker'),
          h('p', { class: 'muted', style: 'font-size:14px' }, t('Bez testů. Napiš, jak chceš znít, a Hlasivka z tvé aktuální scény udělá novou.', 'No tests. Write how you want to sound and Hlasivka turns your current scene into a new one.')))),
        maker, h('div', { class: 'row', style: 'gap:6px' }, ...chips), hits,
        h('div', { class: 'row' }, name, h('button', { class: 'btn primary', onclick: build }, ico('sparkles', 18), t('Vytvořit scénu', 'Create scene'))));
    }

    function home() {
      scene = null;
      const list = store.state.profiles.map((p) => {
        const sc = sceneOf(p.kind, p.name), cur = p.id === store.state.currentId;
        return h('div', { class: 'card srow', style: '--c:' + sc.c },
          h('span', { class: 'ic', html: ico(sc.icon, 20) }),
          h('div', {}, h('b', {}, p.name), h('div', { class: 'note' }, cur ? t('Právě aktivní', 'Active now') : p.hasNoiseProfile ? t('Kalibrovaná', 'Calibrated') : t('Výchozí', 'Default'))),
          h('div', { class: 'row', style: 'gap:6px;flex-wrap:nowrap' },
            !cur && h('button', { class: 'btn small dark', onclick: () => loadScene(p.id) }, t('Použít', 'Use')),
            h('button', { class: 'btn small ghost', 'aria-label': t('Přejmenovat ', 'Rename ') + p.name, html: ico('pencil', 16), onclick: () => rename(p) }),
            store.state.profiles.length > 1 && h('button', { class: 'btn small ghost', 'aria-label': t('Smazat ', 'Delete ') + p.name, html: ico('trash-2', 16), onclick: () => del(p) })));
      });
      const q = seg([[false, t('Celý test', 'Full test')], [true, t('Rychle, bez rozezpívání (~25 s)', 'Quick, no warm-up (~25 s)')]], quick, (v) => { quick = v; }, t('Délka testu', 'Test length'));
      root.replaceChildren(
        h('div', { class: 'head' }, h('div', {}, h('h1', {}, t('Scény', 'Scenes')), h('p', {}, t('Vyber, na co teď mikrofon potřebuješ. Asistent tě provede pár krátkými testy na míru a z výsledku vytvoří novou scénu.', 'Pick what you need the mic for right now. The assistant runs a few short tailored tests and builds a new scene from the result.'))), q),
        h('h2', { style: 'margin:8px 0 14px' }, t('Tvoje scény', 'Your scenes')),
        h('div', { class: 'slist' }, ...list),
        makerCard());
      root.append(h('h2', { style: 'margin:34px 0 14px' }, t('Nová scéna podle mikrofonu', 'New scene tuned to your mic')),
        h('div', { class: 'pick' }, ...SCENES.map((s) => h('button', { class: 'pickc', style: '--c:' + s.c, onclick: () => choose(s) },
          h('span', { class: 'ic', html: ico(s.icon, 26) }), h('b', {}, s.name), h('span', {}, s.desc),
          h('div', { class: 'tests' }, ...s.steps.map((k) => h('i', {}, s.st[k].title)))))));
    }
    // A scene either comes from a short test with your mic (best), or as a ready-made basic package.
    function choose(s) {
      modal(s.name, h('p', { class: 'muted' }, t('Chceš scénu nastavit podle svého mikrofonu? Test trvá asi minutu a zní to pak nejlíp. Nebo ji hned přidám se základním nastavením.',
        'Set this scene up for your mic? The test takes about a minute and sounds best. Or add it right away with the basic settings.')),
      [[t('Bez testu (základ)', 'No test (basic)'), 'ghost', async () => {
        store.edit((p) => s.tweak(p));
        const r = await call('profiles.saveAs', { name: s.name, kind: s.kind });
        if (r.ok) { await store.refresh(); toast('info', t('Scéna „', 'Scene "') + s.name + t('“ je přidaná a aktivní.', '" is added and active.')); home(); }
      }], [t('S testem (doporučeno)', 'With test (recommended)'), 'primary', () => begin(s)]]);
    }
    function rename(p) {
      const inp = h('input', { class: 'input', value: p.name, 'aria-label': t('Název scény', 'Scene name') });
      modal(t('Přejmenovat scénu', 'Rename scene'), h('label', { class: 'field' }, t('Název', 'Name'), inp), [[t('Zrušit', 'Cancel'), 'ghost'], [t('Uložit', 'Save'), 'primary', async () => {
        if (!inp.value.trim()) return false;
        const r = await call('profiles.rename', { id: p.id, name: inp.value.trim() }); if (r.ok) { await store.refresh(); home(); }
      }]]);
    }
    function del(p) {
      modal(t('Smazat scénu „', 'Delete scene "') + p.name + t('“?', '"?'), h('p', { class: 'muted' }, t('Scéna i její naučený šum místnosti zmizí. Nejde to vrátit.', 'The scene and its learned room noise will be gone. This can\'t be undone.')), [[t('Zrušit', 'Cancel'), 'ghost'], [t('Smazat', 'Delete'), 'rec', async () => {
        const r = await call('profiles.delete', { id: p.id }); if (r.ok) { await store.refresh(); home(); }
      }]]);
    }

    async function begin(s) {
      const r = await call('calib.begin', { kind: s.kind });
      if (!r.ok) return;
      scene = s; idx = 0; step();
    }
    function step(report) {
      const key = steps()[idx], st = scene.st[key];
      const bar = h('i'), time = h('span', { class: 'num muted' }, '');
      const cue = st.cue ? h('div', { class: 'cue', style: '--c:' + scene.c, 'aria-live': 'polite' }, t('Připrav se na nejnižší tón', 'Get ready for your lowest note')) : null;
      const recBtn = h('button', { class: 'btn rec', onclick: () => record(st, bar, time, recBtn, cue) }, ico('mic', 18), report ? t('Nahrát znovu', 'Record again') : t('Nahrát', 'Record'));
      root.replaceChildren(
        h('div', { class: 'row between' }, h('div', { class: 'row', style: '--c:' + scene.c }, h('span', { class: 'ic', html: ico(scene.icon, 20) }), h('h1', {}, st.title)),
          h('span', { class: 'muted' }, scene.name + t(', krok ', ', step ') + (idx + 1) + t(' z ', ' of ') + steps().length)),
        progress(),
        h('div', { class: 'stack' },
          h('p', { style: 'font-size:17px' }, st.how),
          h('div', { class: 'say' }, st.say),
          cue,
          h('div', { class: 'card stack' }, h('div', { class: 'row between' }, h('span', { class: 'muted' }, t('Úroveň mikrofonu', 'Mic level')), time), lvl,
            h('div', { class: 'recbar', role: 'progressbar', 'aria-label': t('Průběh nahrávání', 'Recording progress') }, bar)),
          report && h('div', { class: 'report ' + (report.ok ? 'good' : 'bad'), role: 'status' }, report.messageCs),
          h('div', { class: 'row' }, recBtn, h('button', { class: 'btn ghost', onclick: cancel }, t('Zrušit', 'Cancel')))));
      recBtn.focus();
    }
    async function record(st, bar, time, btn, cue) {
      btn.disabled = true;
      const r = await call('calib.startStep', { step: steps()[idx] });
      if (!r.ok) { btn.disabled = false; return; }
      const t0 = performance.now();
      await new Promise((done) => {
        timer = setInterval(() => {
          const sec = (performance.now() - t0) / 1000, f = sec / st.secs;
          bar.style.width = Math.min(100, f * 100) + '%';
          time.textContent = fmt.num(Math.max(0, st.secs - sec), 1) + ' s';
          if (cue) cue.textContent = f < 0.3 ? t('Nízko… drž nejnižší pohodlný tón', 'Low… hold your lowest comfortable note') : f < 0.85 ? t('Teď plynule nahoru', 'Now glide up') : t('Až nahoru, pohodlně', 'All the way up, comfortably');
          if (sec >= st.secs) { clearInterval(timer); timer = null; done(); }
        }, 50);
      });
      const s = await call('calib.stopStep');
      if (!s.ok) return step();
      if (!s.report.ok) return step(s.report);
      idx++;
      if (idx < steps().length) step(); else finish();
    }
    async function finish() {
      root.replaceChildren(h('h1', {}, t('Ladím tvůj zvuk…', 'Tuning your sound…')), h('p', { class: 'muted', style: 'margin-top:8px' },
        t('Měřím šum, barvu hlasu, sykavky a dynamiku, přidám nastavení pro „', 'Measuring noise, voice colour, sibilance and dynamics, adding the settings for "') + scene.name + t('“ a výsledek ověřím na tvé nahrávce.', '" and checking the result on your recording.')));
      const r = await call('calib.compute');
      if (!r.ok) return home();
      const params = JSON.parse(JSON.stringify(r.params));
      const extra = scene.tweak(params);
      store.edit((p) => Object.assign(p, params));
      const name = h('input', { class: 'input', value: scene.name, 'aria-label': t('Název scény', 'Scene name') });
      const ab = seg([[false, t('S Hlasivkou', 'With Hlasivka')], [true, t('Původní', 'Original')]], false, (v) => call('setBypass', { on: v }), t('Porovnat', 'Compare'));
      const fx = h('div', { class: 'grid', style: 'grid-template-columns:repeat(auto-fill,minmax(200px,1fr))' }, ...FX_TOGGLES.map(([, label, get, set]) => {
        const sw = toggle({ label, checked: get(params), onChange: (v) => { set(params, v); store.edit((p) => set(p, v)); } });
        return h('label', { class: 'opt' }, sw, h('span', {}, label));
      }));
      root.replaceChildren(
        h('div', { class: 'row', style: '--c:' + scene.c }, h('span', { class: 'ic', html: ico('check', 22) }), h('h1', {}, t('Scéna je připravená', 'Your scene is ready'))), progress(),
        h('div', { class: 'stack' },
          h('div', { class: 'explain' }, ...r.explanation.map((x) => h('p', {}, x)), ...extra.map((x) => h('p', { class: 'tw' }, x))),
          h('div', { class: 'card stack' }, h('h3', {}, t('Efekty v této scéně', 'Effects in this scene')),
            h('p', { class: 'muted', style: 'font-size:14px' }, t('Zapni jen to, co chceš. Pro nahrávání do DAW nech všechno vypnuté.', 'Switch on only what you want. For recording into a DAW leave everything off.')), fx),
          h('div', { class: 'card stack' }, h('h3', {}, t('Poslechni si rozdíl', 'Hear the difference')),
            h('p', { class: 'muted' }, t('Nové nastavení už běží naživo. Přepínej, nebo si udělej nahrávku před a po v Kontrole mikrofonu.', 'The new settings are already live. Switch back and forth, or record a before/after in the Mic check.')),
            h('div', { class: 'row' }, ab, h('button', { class: 'btn', onclick: () => navigate('test') }, ico('flask-conical', 18), t('Kontrola mikrofonu', 'Mic check')))),
          h('div', { class: 'card stack' }, h('h3', {}, t('Uložit scénu', 'Save the scene')), h('label', { class: 'field' }, t('Název', 'Name'), name),
            h('div', { class: 'row' },
              h('button', { class: 'btn primary', onclick: async () => {
                if (!name.value.trim()) return name.focus();
                const a = await call('calib.apply', { name: name.value.trim(), kind: scene.kind, params });
                if (a.ok) { call('setBypass', { on: false }); await store.refresh(); toast('info', t('Scéna „', 'Scene "') + name.value.trim() + t('“ je uložená a aktivní.', '" is saved and active.')); home(); }
              } }, ico('save', 18), t('Uložit a používat', 'Save and use')),
              h('button', { class: 'btn ghost', onclick: () => begin(scene) }, ico('rotate-ccw', 18), t('Zkusit znovu', 'Try again'))))));
    }
    async function cancel() { clearInterval(timer); timer = null; await call('calib.cancel'); await store.refresh(); home(); }

    addEventListener('hlas:setup', (e) => { const sc = SCENES.find((x) => x.id === e.detail); if (sc && !timer) begin(sc); });
    store.on((w) => { if (w === 'state' && !scene) home(); });
    home();
  },
};
