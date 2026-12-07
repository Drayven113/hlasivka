import { store, call, live } from './app.js';
import { h, fmt, fader, select, icon } from './widgets.js';

const ICONS = {
  master: '<path d="M4 15v-3a8 8 0 0 1 16 0v3"/><rect x="3" y="14" width="5" height="6" rx="2"/><rect x="16" y="14" width="5" height="6" rx="2"/>',
  media: '<rect x="3" y="5" width="18" height="14" rx="3"/><path d="m10 9 5 3-5 3z"/>',
  chat: '<path d="M5 18 3 21V6a2 2 0 0 1 2-2h14a2 2 0 0 1 2 2v10a2 2 0 0 1-2 2z"/><path d="M8 10h8M8 13h5"/>',
  mic: '<rect x="9" y="3" width="6" height="11" rx="3"/><path d="M5 11a7 7 0 0 0 14 0M12 18v3"/>',
};
const SPEAKER = '<path d="M4 9v6h4l5 4V5L8 9z"/><path d="M16.5 8.5a5 5 0 0 1 0 7"/>';
const MUTED = '<path d="M4 9v6h4l5 4V5L8 9z"/><path d="m17 9 5 6M22 9l-5 6"/>';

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
      if (r.ok) { store.state.mixer = r.mixer; store.state.latency = { ...store.state.latency, mediaOpen: r.mediaOpen, chatOpen: r.chatOpen }; paint(); }
    };
    const muteBtn = (label, get, toggle) => {
      const b = h('button', { class: 'mute', 'aria-label': label, onclick: toggle });
      b.paint = () => { const m = get(); b.setAttribute('aria-pressed', String(m)); b.innerHTML = icon(m ? MUTED : SPEAKER); };
      return b;
    };
    const inputOpts = () => [['', 'Vypnuto'], ...store.state.devices.inputs.map((n) => [n, n])];

    const strips = {};
    function strip(key, title, colour, deviceEl, f, mute, status) {
      const st = h('span', { class: 'note' }, '');
      const s = h('section', { class: 'strip', 'aria-label': title },
        h('div', { class: 't' }, h('span', { class: 'ic', style: 'background:' + colour, html: icon(ICONS[key]) }), h('h2', {}, title)),
        h('div', { class: 'dev' }, deviceEl), f, h('div', { class: 'foot' }, st, mute));
      strips[key] = { f, mute, st, status, deviceEl };
      return s;
    }

    const masterDev = select([['', 'Výchozí výstup Windows'], ...store.state.devices.outputs.map((n) => [n, n])], store.state.selected.monitorOutput,
      async (v) => { const r = await call('setDevices', { monitorOutput: v }); if (r.ok) store.setState(r.state); }, 'Sluchátka');
    const mediaDev = select(inputOpts(), M().mediaDevice || '', (v) => send({ mediaDevice: v }), 'Zdroj médií');
    const chatDev = select(inputOpts(), M().chatDevice || '', (v) => send({ chatDevice: v }), 'Zdroj chatu');
    const micInfo = h('div', {}, '');

    const grid = h('div', { class: 'mixer' },
      strip('master', 'Master', '#151816', masterDev,
        vfader({ label: 'Master hlasitost', min: -60, max: 6, value: M().masterDb ?? 0, colour: '#151816', onInput: (v) => send({ masterDb: v }) }),
        muteBtn('Ztlumit sluchátka', () => !!M().masterMute, () => send({ masterMute: !M().masterMute })), () => 'Sluchátka'),
      strip('media', 'Média', 'var(--media)', mediaDev,
        vfader({ label: 'Hlasitost médií', min: -60, max: 6, value: M().mediaDb ?? 0, colour: 'var(--media)', onInput: (v) => send({ mediaDb: v }) }),
        muteBtn('Ztlumit média', () => !!M().mediaMute, () => send({ mediaMute: !M().mediaMute })),
        () => (!M().mediaDevice ? 'Nepřipojeno' : store.state.latency.mediaOpen ? 'Připojeno' : 'Zařízení neodpovídá')),
      strip('chat', 'Chat', 'var(--chat)', chatDev,
        vfader({ label: 'Hlasitost chatu', min: -60, max: 6, value: M().chatDb ?? 0, colour: 'var(--chat)', onInput: (v) => send({ chatDb: v }) }),
        muteBtn('Ztlumit chat', () => !!M().chatMute, () => send({ chatMute: !M().chatMute })),
        () => (!M().chatDevice ? 'Nepřipojeno' : store.state.latency.chatOpen ? 'Připojeno' : 'Zařízení neodpovídá')),
      strip('mic', 'Mic', 'var(--mic)', micInfo,
        vfader({ label: 'Tvoje hlasitost ve vysílání', min: -60, max: 6, value: M().micDb ?? 0, colour: 'var(--mic)', onInput: (v) => send({ micDb: v }) }),
        muteBtn('Ztlumit mikrofon', () => !!store.state.settings.mute, async () => { const r = await call('setMute', { on: !store.state.settings.mute }); if (r.ok) { store.state.settings.mute = r.mute; store.setState(store.state); } }),
        () => 'Do vysílání'));

    const mix = fader({ label: 'ChatMix', min: -1, max: 1, step: 0.01, value: M().chatMix ?? 0, def: 0,
      format: (v) => (Math.abs(v) < 0.02 ? 'Vyrovnané' : v < 0 ? 'Víc médií' : 'Víc chatu'), onInput: (v) => send({ chatMix: v }) });
    const chatmix = h('div', { class: 'chatmix' },
      h('span', { class: 'row', style: 'gap:8px;color:var(--media);flex-wrap:nowrap', html: icon(ICONS.media, 'width="20" height="20"') + '<b style="color:var(--ink)">Média</b>' }),
      mix,
      h('span', { class: 'row', style: 'gap:8px;color:var(--chat);flex-wrap:nowrap', html: '<b style="color:var(--ink)">Chat</b>' + icon(ICONS.chat, 'width="20" height="20"') }));

    const warn = h('div', { class: 'warnbox', role: 'status', hidden: true });
    const guide = h('details', { class: 'card', open: !(M().mediaDevice || M().chatDevice) },
      h('summary', { style: 'cursor:pointer;font-weight:700;font-size:17px' }, 'Jak dostat Discord do Chatu a hudbu do Médií'),
      h('div', { class: 'stack', style: 'margin-top:12px' },
        h('p', { class: 'muted' }, 'Windows neumí přidat nové zvukové zařízení bez ovladače, takže kanály Média a Chat jedou přes virtuální kabely od VB-Audio. Hlasivka z nich poslouchá a míchá je do tvých sluchátek.'),
        h('ol', { class: 'guide' },
          h('li', {}, 'Nainstaluj ', h('b', {}, 'VB-CABLE A+B'), ' z ', h('a', { href: 'https://vb-audio.com/Cable/', target: '_blank', rel: 'noopener', style: 'color:var(--chat)' }, 'vb-audio.com/Cable'), ' (donationware), vedle běžného VB-CABLE pro mikrofon. Restartuj PC.'),
          h('li', {}, 'Ve Windows: Nastavení → Systém → Zvuk. Otevři ', h('b', {}, 'CABLE-A Input'), ' a přejmenuj ho na ', h('b', {}, 'Hlasivka Chat'), ', ', h('b', {}, 'CABLE-B Input'), ' na ', h('b', {}, 'Hlasivka Media'), ' a nahrávací ', h('b', {}, 'CABLE Output'), ' na ', h('b', {}, 'Hlasivka Mic'), '.'),
          h('li', {}, 'Výchozí výstup Windows nastav na ', h('b', {}, 'Hlasivka Media'), '. Hudba, hry i prohlížeč pak půjdou do kanálu Média.'),
          h('li', {}, 'V Discordu dej ', h('b', {}, 'Výstupní zařízení: Hlasivka Chat'), ' a ', h('b', {}, 'Vstupní zařízení: Hlasivka Mic'), '.'),
          h('li', {}, 'Tady v Mixeru vyber u Médií ', h('b', {}, 'CABLE-B Output'), ', u Chatu ', h('b', {}, 'CABLE-A Output'), ' a u Masteru svoje sluchátka.')),
        h('p', { class: 'note' }, 'Hlasivka musí běžet, jinak zvuk z Médií a Chatu neuslyšíš. Proto se zavřením okna schová do lišty.')));

    function paint() {
      const m = M(), s = store.state;
      strips.master.f.setValue(m.masterDb ?? 0); strips.media.f.setValue(m.mediaDb ?? 0); strips.chat.f.setValue(m.chatDb ?? 0); strips.mic.f.setValue(m.micDb ?? 0);
      for (const k in strips) { strips[k].mute.paint(); strips[k].st.textContent = strips[k].status(); }
      mix.setValue(m.chatMix ?? 0);
      micInfo.replaceChildren(h('span', {}, s.selected.input || 'Výchozí mikrofon'), h('br'), h('span', { class: 'note' }, 'Profil: ' + s.profile.name));
      const loop = (m.mediaDevice || m.chatDevice) && !s.selected.monitorOutput;
      warn.hidden = !loop;
      warn.textContent = 'U Masteru vyber konkrétní sluchátka. Když necháš „Výchozí výstup Windows“ a ten je nastavený na Hlasivka Media, zvuk by se točil dokola.';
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
      for (const [sel, k] of [[mediaDev, 'mediaDevice'], [chatDev, 'chatDevice']]) {
        sel.replaceChildren(...inputOpts().map(([v, t]) => h('option', { value: v }, t)));
        sel.value = M()[k] || '';
      }
      paint();
    });

    el.append(
      h('div', { class: 'head' }, h('div', {}, h('h1', {}, 'Mixer'), h('p', {}, 'Média, Chat a tvůj mikrofon na jednom místě. ChatMix jedním tahem přelije hlasitost mezi hrou nebo hudbou a kamarády.'))),
      warn, grid, chatmix, h('div', { style: 'height:14px' }), guide);
    if (!store.state.mixer) store.state.mixer = { mediaDevice: '', chatDevice: '', mediaDb: 0, chatDb: 0, micDb: 0, masterDb: 0, chatMix: 0 };
    paint();
  },
};
