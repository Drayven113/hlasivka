import { store, call, live, installCable } from './app.js';
import { h, fmt, fader, select, toggle } from './widgets.js';
import { t } from './i18n.js';
import { ico } from './icons.js';

const ICONS = { master: 'headphones', media: 'tv-minimal-play', chat: 'message-circle', mic: 'mic' };

// Vertical fader: drag, wheel, arrow keys; double-click resets to 0 dB.
function vfader({ label, min, max, value, colour, onInput }) {
  const input = h('input', { type: 'range', min, max, step: 0.5, 'aria-label': label, style: '--c:' + colour });
  const val = h('div', { class: 'val' });
  const vm = h('i');
  const meterEl = h('div', { class: 'vm', style: '--c:' + colour, 'aria-hidden': 'true' }, vm);
  const set = (v, fire) => {
    input.value = v;
    input.style.setProperty('--p', (((v - min) / (max - min)) * 100).toFixed(1) + '%');
    val.textContent = (v > 0 ? '+' : '') + fmt.num(v, 1).replace(',0', '');
    input.setAttribute('aria-valuetext', fmt.db(v));
    if (fire) onInput(v);
  };
  input.addEventListener('input', () => set(+input.value, true));
  input.addEventListener('dblclick', () => set(0, true));
  input.addEventListener('wheel', (e) => { e.preventDefault(); set(Math.min(max, Math.max(min, +input.value - Math.sign(e.deltaY))), true); }, { passive: false });
  set(value, false);
  const el = h('div', { class: 'vf' }, val, input, meterEl);
  el.setValue = (v) => { if (document.activeElement !== input) set(v, false); };
  el.setLevel = (db) => { vm.style.height = Math.max(0, Math.min(100, ((db + 60) / 60) * 100)).toFixed(1) + '%'; };
  return el;
}

export default {
  mount(el) {
    const M = () => store.state.mixer || {};
    const send = async (patch) => {
      Object.assign(store.state.mixer, patch);
      const r = await call('mixer.set', patch);
      if (r.ok) { store.state.mixer = r.mixer; store.state.latency = { ...store.state.latency, mediaOpen: r.mediaOpen, chatOpen: r.chatOpen, voiceOpen: r.voiceOpen }; paint(); }
    };
    const muteBtn = (label, get, toggle) => {
      const b = h('button', { class: 'mute', 'aria-label': label, onclick: toggle });
      b.paint = () => { const m = get(); b.setAttribute('aria-pressed', String(m)); b.innerHTML = ico(m ? 'volume-x' : 'volume-2', 18); };
      return b;
    };

    const strips = {};
    function strip(key, title, colour, deviceEl, f, mute, status) {
      const st = h('span', { class: 'note' }, '');
      const s = h('section', { class: 'strip', 'aria-label': title },
        h('div', { class: 't' }, h('span', { class: 'ic', style: '--c:' + colour, html: ico(ICONS[key], 20) }), h('h2', {}, title)),
        h('div', { class: 'dev' }, deviceEl), f, h('div', { class: 'foot' }, st, mute));
      strips[key] = { f, mute, st, status, deviceEl };
      return s;
    }

    const masterDev = select([['', t('Výchozí výstup Windows', 'Windows default output')], ...store.state.devices.outputs.map((n) => [n, n])], store.state.selected.monitorOutput,
      async (v) => { const r = await call('setDevices', { monitorOutput: v }); if (r.ok) store.setState(r.state); }, t('Sluchátka', 'Headphones'));
    // Media and Chat sources are picked automatically (the A/B cable returns); the user only chooses how they sound.
    const mediaDev = select([[0, t('Poslech: beze změny', 'Listening: as is')], [1, t('Hry: kroky a zvuky', 'Games: footsteps & cues')], [2, t('Filmy: čistší dialogy', 'Movies: clearer dialogue')], [3, t('Hudba: plnější basy', 'Music: fuller bass')]].map(([v, x]) => [String(v), x]),
      String(M().mediaEq || 0), (v) => send({ mediaEq: +v }), t('Poslech médií', 'Media listening'));
    const chatDev = select([['0', t('Hlasy: beze změny', 'Voices: as is')], ['1', t('Hlasy: větší srozumitelnost', 'Voices: extra clarity')]],
      String(M().chatEq || 0), (v) => send({ chatEq: +v }), t('Poslech chatu', 'Chat listening'));
    const micInfo = h('div', {}, '');

    const grid = h('div', { class: 'mixer' },
      strip('master', 'Master', 'var(--ink)', masterDev,
        vfader({ label: t('Master hlasitost', 'Master volume'), min: -60, max: 6, value: M().masterDb ?? 0, colour: 'var(--ink)', onInput: (v) => send({ masterDb: v }) }),
        muteBtn(t('Ztlumit sluchátka', 'Mute headphones'), () => !!M().masterMute, () => send({ masterMute: !M().masterMute })), () => t('Sluchátka', 'Headphones')),
      strip('media', t('Média', 'Media'), 'var(--media)', mediaDev,
        vfader({ label: t('Hlasitost médií', 'Media volume'), min: -60, max: 6, value: M().mediaDb ?? 0, colour: 'var(--media)', onInput: (v) => send({ mediaDb: v }) }),
        muteBtn(t('Ztlumit média', 'Mute media'), () => !!M().mediaMute, () => send({ mediaMute: !M().mediaMute })),
        () => (!M().mediaDevice ? t('Nenalezeno, nastav níže', 'Not found, set up below') : store.state.latency.mediaOpen ? t('Připojeno', 'Connected') : t('Zařízení neodpovídá', 'Device not responding'))),
      strip('chat', 'Chat', 'var(--chat)', chatDev,
        vfader({ label: t('Hlasitost chatu', 'Chat volume'), min: -60, max: 6, value: M().chatDb ?? 0, colour: 'var(--chat)', onInput: (v) => send({ chatDb: v }) }),
        muteBtn(t('Ztlumit chat', 'Mute chat'), () => !!M().chatMute, () => send({ chatMute: !M().chatMute })),
        () => (!M().chatDevice ? t('Nenalezeno, nastav níže', 'Not found, set up below') : store.state.latency.chatOpen ? t('Připojeno', 'Connected') : t('Zařízení neodpovídá', 'Device not responding'))),
      strip('mic', 'Mic', 'var(--mic)', micInfo,
        vfader({ label: t('Tvoje hlasitost ve vysílání', 'Your level on air'), min: -60, max: 6, value: M().micDb ?? 0, colour: 'var(--mic)', onInput: (v) => send({ micDb: v }) }),
        muteBtn(t('Ztlumit mikrofon', 'Mute mic'), () => !!store.state.settings.mute, async () => { const r = await call('setMute', { on: !store.state.settings.mute }); if (r.ok) { store.state.settings.mute = r.mute; store.setState(store.state); } }),
        () => t('Do vysílání', 'On air')));

    const mix = fader({ label: 'ChatMix', min: -1, max: 1, step: 0.01, value: M().chatMix ?? 0, def: 0,
      format: (v) => (Math.abs(v) < 0.02 ? t('Vyrovnané', 'Balanced') : v < 0 ? t('Víc médií', 'More media') : t('Víc chatu', 'More chat')), onInput: (v) => send({ chatMix: v }) });
    const chatmix = h('div', { class: 'chatmix' },
      h('span', { class: 'row', style: 'gap:8px;color:var(--media);flex-wrap:nowrap', html: ico(ICONS.media, 20) + '<b style="color:var(--ink)">' + t('Média', 'Media') + '</b>' }),
      mix,
      h('span', { class: 'row', style: 'gap:8px;color:var(--chat);flex-wrap:nowrap', html: '<b style="color:var(--ink)">Chat</b>' + ico(ICONS.chat, 20) }));

    const shareFader = fader({ label: t('Hlasitost médií v mikrofonu', 'Media level in the mic'), min: -40, max: 0, step: 1, value: M().shareDb ?? -12, def: -12, format: (v) => fmt.db(v), onInput: (v) => send({ shareDb: v }) });
    const shareT = toggle({ label: t('Média i do mikrofonu', 'Media into the mic'), checked: !!M().shareMedia, onChange: (v) => send({ shareMedia: v }) });
    const share = h('div', { class: 'card stack' },
      h('label', { class: 'opt' }, shareT,
        h('span', {}, h('b', {}, t('Poslat Média i do virtuálního mikrofonu', 'Send Media to the virtual mic too')), h('br'),
          h('span', { class: 'note' }, t('Ostatní (Discord, stream) uslyší tvoji hudbu nebo hru k hlasu. Vypnuto = slyšíš to jen ty. Do výstupu Windows proto vybírej Hlasivka Media, ne Mic Feed.', 'Others (Discord, stream) hear your music or game along with your voice. Off = only you hear it. Pick Hlasivka Media as the Windows output, never Mic Feed.')))),
      shareFader);
    const duckFader = fader({ label: t('O kolik se média ztlumí', 'How far Media drops'), min: -20, max: -6, step: 1, value: M().duckDb ?? -12, def: -12, format: (v) => fmt.db(v), onInput: (v) => send({ duckDb: v }) });
    const duckT = toggle({ label: t('Ztlumit média, když mluvíš', 'Lower Media while you speak'), checked: !!M().duck, onChange: (v) => send({ duck: v }) });
    const duck = h('div', { class: 'card stack' },
      h('label', { class: 'opt' }, duckT,
        h('span', {}, h('b', {}, t('Ducking: hra nebo hudba se ztlumí pod tvým hlasem', 'Ducking: game or music dips under your voice')), h('br'),
          h('span', { class: 'note' }, t('Když začneš mluvit, Média se ztlumí (slyšíš je ty i ostatní, pokud máš Mic feed) a po pauze se pomalu vrátí. Výchozích −12 dB je zvuk, který ještě drží atmosféru, ale hlas je jasně nad ním.', 'When you start talking, Media dips (for you and for others if Mic feed is on) and slowly comes back after a pause. The default −12 dB keeps the atmosphere but puts your voice clearly on top.')))),
      duckFader);
    const warn = h('div', { class: 'warnbox', role: 'status', hidden: true });
    // Media / Chat need two extra virtual cables (VB-CABLE A+B). Hlasivka installs and renames them itself.
    const findIn = (re) => store.state.devices.inputs.find((n) => re.test(n)) || '';
    const autoPick = () => {
      const patch = {};
      for (const [k, re] of [['mediaDevice', /Hlasivka Media Return|CABLE-A Output/i], ['chatDevice', /Hlasivka Chat Return|CABLE-B Output/i]]) {
        const want = findIn(re), cur = M()[k] || '';
        if (cur.startsWith('app:')) continue;  // an app picked in "Zvuk z aplikací" wins over cables
        if (want && cur !== want) patch[k] = want;
        else if (!want && cur && !/cable|hlasivka/i.test(cur)) patch[k] = '';  // never let a real mic sit in Media / Chat
      }
      if (Object.keys(patch).length) send(patch);
    };
    // Per-application capture (Windows process loopback): no virtual cable needed.
    const appSel = {}, appMute = {};
    const appRow = (key, label) => {
      const sel = h('select', { class: 'input', style: 'min-width:220px', onchange: async () => {
        const prev = M()[key] || '', next = sel.value;
        if (prev.startsWith('app:') && appMute[key]?.checked) { await call('mixer.muteApp', { exe: prev.slice(4), mute: false }); appMute[key].checked = false; }
        send({ [key]: next });
      } });
      const mute = h('input', { type: 'checkbox', onchange: async () => {
        const cur = M()[key] || '';
        if (!cur.startsWith('app:')) { mute.checked = false; return; }
        await call('mixer.muteApp', { exe: cur.slice(4), mute: mute.checked });
      } });
      appSel[key] = sel; appMute[key] = mute;
      return h('div', { class: 'stack' },
        h('div', { class: 'row' }, h('b', { style: 'min-width:70px' }, label), sel),
        h('label', { class: 'opt note' }, mute, h('span', {}, t('Ztlumit původní zvuk aplikace (zkušební), slyšíš ji jen přes Hlasivku', 'Mute the app\'s own sound (experimental), so you only hear it through Hlasivka'))));
    };
    let appList = [];
    async function refreshApps() {
      const r = await call('mixer.apps', {});
      appList = (r && r.apps) || [];
      for (const key of ['mediaDevice', 'chatDevice', 'voiceApp']) {
        const cur = M()[key] || '';
        const opts = [['', key === 'voiceApp' ? t('Můj mikrofon (bez AI hlasu)', 'My microphone (no AI voice)') : t('Kabel nebo nic', 'Cable or nothing')], ...appList.map((a) => ['app:' + a.exe, a.exe + (a.active ? '' : t(' (zrovna ticho)', ' (silent now)'))])];
        if (cur.startsWith('app:') && !opts.some(([v]) => v === cur)) opts.push([cur, cur.slice(4) + t(' (neběží)', ' (not running)')]);
        else if (cur && !cur.startsWith('app:')) opts.push([cur, cur]);
        appSel[key].replaceChildren(...opts.map(([v, x]) => h('option', { value: v }, x)));
        appSel[key].value = cur;
      }
    }
    const apps = h('div', { class: 'card stack' },
      h('div', { class: 'row' }, h('b', { style: 'font-size:17px' }, t('Zvuk z aplikací (bez kabelů)', 'Sound from apps (no cables)')),
        h('button', { class: 'btn', onclick: refreshApps }, ico('refresh-cw', 18), t('Obnovit seznam', 'Refresh list'))),
      h('p', { class: 'muted' }, t('Vyber aplikaci, která už hraje (třeba Spotify, Discord nebo prohlížeč), a Hlasivka její zvuk vezme přímo, bez VB-CABLE A+B. Funguje ve Windows 11 a v novějších verzích Windows 10 (Microsoft uvádí build 20348 a novější). Pokud aplikaci nevidíš, pusť v ní zvuk a dej Obnovit.', 'Pick an app that is already playing (Spotify, Discord, your browser) and Hlasivka takes its sound directly, no VB-CABLE A+B needed. Works on Windows 11 and recent Windows 10 builds (Microsoft lists build 20348 or newer). If you don\'t see the app, play something in it and hit Refresh.')),
      appRow('mediaDevice', t('Média', 'Media')), appRow('chatDevice', t('Chat', 'Chat')),
      h('div', { class: 'stack' },
        h('b', {}, t('AI hlas z jiné aplikace', 'AI voice from another app')),
        h('p', { class: 'muted' }, t('Postup s VCClientem: ve VCClientu nastav vstup na svůj skutečný mikrofon a vyber model (Beatrice v2 běží jen na procesoru). Chunk Size zvyšuj, dokud zvuk nekoktá, menší blok znamená menší zpoždění. Výstup nech na běžném zařízení a po zapnutí hlasu vyber tady aplikaci, která zrovna hraje (v seznamu je bez poznámky „zrovna ticho“). Pokud VCClient běží v prohlížeči, bude to prohlížeč, a Hlasivka pak vezme veškerý zvuk z něj. Hlasivka místo mikrofonu vezme výstup té aplikace a pošle ho přes svůj řetězec do virtuálního mikrofonu. Zpoždění je součet obou programů.', 'VCClient setup: in VCClient set the input to your real microphone and pick a model (Beatrice v2 runs on the CPU only). Raise Chunk Size until the audio stops stuttering, a smaller block means less delay. Leave its output on a normal device and, with the voice running, pick here the app that is playing right now (it has no \"silent now\" note). If VCClient runs in a browser, that is the browser, and Hlasivka will take all sound from it. Hlasivka then takes that app\'s output instead of the microphone and sends it through its chain to the virtual mic. The delay is the sum of both programs.')),
        h('p', { class: 'muted' }, t('Alternativa přes kabel: ve VCClientu dej výstup na CABLE Input a tady v Mikrofonu vyber CABLE Output. Modely mají vlastní licence (např. Beatrice JVS Corpus je jen nekomerční), a hlasy vytvořené AI se mají označovat.', 'Cable alternative: set VCClient\'s output to CABLE Input and pick CABLE Output as the microphone here. Models have their own licences (for example Beatrice JVS Corpus is non-commercial) and AI-generated voices should be labelled.')),
        appRow('voiceApp', t('AI hlas', 'AI voice'))));
    refreshApps();
    const guide = h('details', { class: 'card', open: !(M().mediaDevice || M().chatDevice) },
      h('summary', { style: 'cursor:pointer;font-weight:700;font-size:17px' }, t('Nastavit Média a Chat', 'Set up Media and Chat')),
      h('div', { class: 'stack', style: 'margin-top:12px' },
        h('p', { class: 'muted' }, t('Kanály Média a Chat potřebují dva extra virtuální kabely, VB-CABLE A+B. VB-Audio je dává jen po dobrovolném daru (od asi 5 €) přes osobní odkaz, takže je Hlasivka sama stáhnout nemůže. Postup: otevři obchod VB-Audio, po daru stáhni zip, nech ho ve složce Stažené a klikni na „Nainstalovat stažený balíček“. Hlasivka ho najde, nainstaluje a přejmenuje na „Hlasivka Media“ a „Hlasivka Chat“.',
          'The Media and Chat channels need two extra virtual cables, VB-CABLE A+B. VB-Audio only gives them out after a voluntary donation (from about €5) through a personal link, so Hlasivka can\'t download them itself. Steps: open the VB-Audio shop, download the zip after donating, leave it in your Downloads folder and click "Install downloaded package". Hlasivka finds it, installs it and renames the cables to "Hlasivka Media" and "Hlasivka Chat".')),
        h('div', { class: 'row' },
          h('button', { class: 'btn', onclick: () => call('openLink', { url: 'https://shop.vb-audio.com/en/win-apps/12-vb-cable.html' }) }, ico('globe', 18), t('Otevřít obchod VB-Audio', 'Open the VB-Audio shop')),
          h('button', { class: 'btn primary', onclick: async () => { const r = await installCable(true); if (r.ok) autoPick(); } }, ico('download', 18), t('Nainstalovat stažený balíček', 'Install downloaded package')),
          h('button', { class: 'btn', onclick: autoPick }, ico('refresh-cw', 18), t('Najít zařízení', 'Find devices'))),
        h('ol', { class: 'guide' },
          h('li', {}, t('Výchozí výstup Windows nastav na ', 'Set the Windows default output to '), h('b', {}, 'Hlasivka Media'), t('. Hudba, hry i prohlížeč pak půjdou do Médií.', '. Music, games and the browser then go to Media.')),
          h('li', {}, t('V Discordu: výstup ', 'In Discord: output '), h('b', {}, 'Hlasivka Chat'), t(', vstup ', ', input '), h('b', {}, 'Hlasivka Mic'), '.'),
          h('li', {}, t('U Masteru tady vyber svoje sluchátka.', 'Pick your headphones on the Master strip here.'))),
        h('p', { class: 'note' }, t('Hlasivka musí běžet, jinak zvuk z Médií a Chatu neuslyšíš. Proto se zavřením okna schová do lišty.', 'Hlasivka has to be running or you won\'t hear Media and Chat. That\'s why closing the window hides it in the tray.'))));

    function paint() {
      const m = M(), s = store.state;
      for (const k in appSel) { const v = m[k] || ''; if ([...appSel[k].options].some((o) => o.value === v)) appSel[k].value = v; }
      strips.master.f.setValue(m.masterDb ?? 0); strips.media.f.setValue(m.mediaDb ?? 0); strips.chat.f.setValue(m.chatDb ?? 0); strips.mic.f.setValue(m.micDb ?? 0);
      for (const k in strips) { strips[k].mute.paint(); strips[k].st.textContent = strips[k].status(); }
      mix.setValue(m.chatMix ?? 0); shareFader.setValue?.(m.shareDb ?? -12); shareT.set(m.shareMedia); duckFader.setValue?.(m.duckDb ?? -12); duckT.set(m.duck);
      micInfo.replaceChildren(h('span', {}, s.selected.input || t('Výchozí mikrofon', 'Default mic')), h('br'), h('span', { class: 'note' }, t('Scéna: ', 'Scene: ') + s.profile.name));
      const loop = (m.mediaDevice || m.chatDevice) && !s.selected.monitorOutput;
      warn.hidden = !loop;
      warn.textContent = t('U Masteru vyber konkrétní sluchátka. Když necháš „Výchozí výstup Windows“ a ten je nastavený na Hlasivka Media, zvuk by se točil dokola.', 'Pick real headphones on the Master strip. If it stays on "Windows default output" while that is Hlasivka Media, the sound would loop.');
    }
    live.subs.meters.add((m) => {
      if (el.offsetParent === null) return;
      strips.media.f.setLevel(m.mediaPeakDb ?? -120);
      strips.chat.f.setLevel(m.chatPeakDb ?? -120);
      strips.mic.f.setLevel(m.broadcastPeakDb);
      strips.master.f.setLevel(Math.max(m.monitorPeakDb, m.mediaPeakDb ?? -120, m.chatPeakDb ?? -120));
    });
    store.on((w) => {
      if (w !== 'state') return;
      masterDev.value = store.state.selected.monitorOutput;
      masterDev.replaceChildren(...[['', t('Výchozí výstup Windows', 'Windows default output')], ...(store.state.devices.speakers || store.state.devices.outputs).map((n) => [n, n])].map(([v, x]) => h('option', { value: v }, x)));
      masterDev.value = store.state.selected.monitorOutput;
      mediaDev.value = String(M().mediaEq || 0); chatDev.value = String(M().chatEq || 0);
      autoPick();
      paint();
    });

    el.append(
      h('div', { class: 'head' }, h('div', {}, h('h1', {}, t('Mixer', 'Mixer')), h('p', {}, t('Média jsou hry, YouTube, Netflix a hudba, Chat je Discord nebo Teams. ChatMix jedním tahem přelije hlasitost mezi hrou a kamarády, Master ztlumí všechno.', 'Media is games, YouTube, Netflix and music, Chat is Discord or Teams. ChatMix shifts the balance between the game and your friends in one move, Master turns everything down.')))),
      warn, grid, chatmix, h('div', { style: 'height:14px' }), apps, h('div', { style: 'height:14px' }), share, h('div', { style: 'height:14px' }), duck, h('div', { style: 'height:14px' }), guide);
    if (!store.state.mixer) store.state.mixer = { mediaDevice: '', chatDevice: '', mediaDb: 0, chatDb: 0, micDb: 0, masterDb: 0, chatMix: 0 };
    autoPick();
    paint();
  },
};
