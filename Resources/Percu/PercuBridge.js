/* ══════════════════════════════════════════════════════════════════
   PERCUSPÍN · la página dentro de Valley S.
   Valley S. añade este script al final de Percuspin.html cuando abre la ventana del instrumento Percuspín.
   La página sigue siendo la misma; aquí solo se cambia:
   - el kit con el que arranca: el de la pista;
   - el sonido: lo pone Valley (pasa por la pista y sus efectos), no el navegador. El bucle, los golpes, el teclado
     y el REDOBLE los toca Valley con los mismos golpes que las notas MIDI;
   - el tempo: el del proyecto;
   - el puercoespín y las luces de los pads: se mueven también con cada nota MIDI;
   - un clip de audio de Valley se puede soltar en cualquier pad.
   Fuera de Valley (sin window.__JUCE__) no hace nada.
   ══════════════════════════════════════════════════════════════════ */
(function () {
  const J = window.__JUCE__, D = J && J.initialisationData;
  if (!D || !D.percu || !D.percu.length || !J.backend) return;

  const first = (k, d) => (D[k] && D[k].length ? D[k][0] : d);
  const send = (id, o) => { try { J.backend.emitEvent(id, o || {}); } catch (e) { /* sin Valley */ } };
  /* JSON solo con ASCII (los acentos como \u00da): algunos puentes (WebKitGTK de JUCE) leen los mensajes como Latin-1 */
  const ascii = (js) => js.replace(/[\u007f-\uffff]/g, (c) => '\\u' + c.charCodeAt(0).toString(16).padStart(4, '0'));

  let kit0 = null;
  try { kit0 = JSON.parse(first('percu', 'null')); } catch (e) { kit0 = null; }
  let tempo = +first('tempo', 0) || (kit0 && kit0.bpm) || 174, lastPad = +first('pad', 0);
  const preset0 = +first('preset', -1);
  const atTempo = (kit) => { kit.bpm = tempo; for (const p of kit.pads) p.snd.bpm = tempo; return kit; };
  if (kit0) atTempo(kit0);

  /* 1. Arranca con el kit de la pista (no con el último que se usó en esta ventana), sin pasar por el formato comprimido */
  const sget = Store.get.bind(Store), START = {}, unpackKit = B.unpackKit;
  B.unpackKit = (P, sounds) => (P === START ? JSON.parse(JSON.stringify(kit0)) : unpackKit(P, sounds));
  Store.get = (k, d) => {
    if (k === 'last' && kit0) return START;
    if (k === 'cur') return preset0 >= 0 ? { src: 'k', i: preset0 } : null;
    if (k === 'pad') return lastPad;
    /* el tempo es el del proyecto, y las notas MIDI llegan por la pista */
    if (k === 'set') return Object.assign({}, sget(k, d), { styleBpm: false, midi: false });
    return sget(k, d);
  };

  /* 2. El sonido lo pone Valley S.: el reloj es el de la página y cada golpe llega como evento */
  const clock = { get currentTime() { return performance.now() / 1000; }, state: 'running', resume() {}, sampleRate: 48000 };
  const vel = () => Math.max(1, Math.min(127, App.set.vel || 127)) / 127;
  const mask = (a) => (a || []).reduce((m, s) => m | (1 << s), 0);
  const pattern = () => {
    const pt = B.PATTERNS[App.kit && App.kit.style] || B.PATTERNS[App.style] || B.PATTERNS.libre;
    return { on: !!Player.playing, kickSteps: mask(pt.kick), snareSteps: mask(pt.snare), kick: !!App.set.kick, snare: !!App.set.caja, vel: vel() };
  };
  const hit = (i, a) => { sync(); send('percu:hit', { pad: i, vel: Math.max(0, Math.min(1, a * vel())) }); };
  Object.assign(Player, {
    ctx: clock,
    ensure() { this.ctx = clock; return clock; },
    mk() { return null; },
    set() {}, setX() {}, setNote() {}, flushNotes() {}, flushAll() {}, setCaja() {}, mkKick() {}, route() {}, mix() {}, fire() {}, aux() {}, tick() {},
    hit(i, a) { hit(i, a === undefined ? 1 : a); },
    play() { if (this.playing) return; this.playing = true; sync(); sendPattern(true); UI.transport(); },
    stop() { if (!this.playing) return; this.playing = false; sendPattern(true); UI.transport(); },
    toggle() { if (this.playing) this.stop(); else this.play(); },
    once(i, nk) { if (nk) { sync(); send('percu:note', { pad: i, tr: nk, vel: vel() }); } else hit(i, 1); },
    note(nk) { this.once(App.pad, nk); },
    roll() { sync(); send('percu:roll', { pad: App.pad }); },
  });

  /* 3. Cada cambio del kit va a Valley (como mucho cada 80 ms) */
  let lastSent = '', lastMon = '', lastPat = '', ready = false, turn = 0;   // turn: el último kit que ha llegado de Valley
  function sendPattern(force) {
    const p = pattern(), key = JSON.stringify(p);
    if (force || (Player.playing && key !== lastPat)) { lastPat = key; send('percu:pattern', p); }
  }
  function sync() {
    const kit = App.kit; if (!ready || !kit) return;
    if (kit.bpm !== tempo) { atTempo(kit); kit.pads.forEach((p, i) => { App.bump(i); App.renderPad(i, {}); }); App.renderCaja(); UI.top(); UI.transport(); LCD.dirty = true; }
    const js = JSON.stringify(kit);
    if (js !== lastSent) { lastSent = js; send('percu:kit', { n: turn, json: ascii(js), preset: App.cur && App.cur.src === 'k' && !App.dirty ? App.cur.i : -1 }); }
    if (App.pad !== lastPad) { lastPad = App.pad; send('percu:pad', { pad: lastPad }); }
    const band = App.set.monBand ? App.view.band : 0, mon = band + '|' + App.set.vol;
    if (mon !== lastMon) { lastMon = mon; send('percu:monitor', { band, vol: App.set.vol }); }
    sendPattern(false);
  }
  setInterval(sync, 80);

  const samples = window.valleySamples(J.backend, send);

  /* 4. Lo que llega de Valley S. */
  J.backend.addEventListener('percu:hits', (m) => {
    const now = clock.currentTime;
    for (const h of (m && m.list) || []) {
      if (h.pad === App.pad) { Player.last = now; Player.lastDur = h.dur || Player.lastDur || 0.4; }
      LCD.hit(now, h.vel); UI.flash(h.pad, 0);
    }
  });
  J.backend.addEventListener('percu:setKit', (m) => {
    let kit = null; try { kit = JSON.parse(m.json); } catch (e) { turn = m.n; return; }
    samples.when(kit, () => {
      turn = m.n; atTempo(kit); App.cur = m.preset >= 0 ? { src: 'k', i: m.preset } : null; lastPad = m.pad;
      if (STYLE_ALL.includes(kit.style)) App.style = kit.style;
      App.setKit(kit, { silent: true, pad: m.pad }); App.dirty = false; lastSent = JSON.stringify(App.kit);
      if (m.sel) { App.sel = App.K.parts.length - 1; App.tab = 'capas'; UI.partsAll(); }
      UI.top(); UI.presets(); UI.styles(); UI.transport();
    });
  });
  J.backend.addEventListener('percu:selectPad', (m) => { lastPad = m.pad; App.selectPad(m.pad); });
  J.backend.addEventListener('percu:tempo', (m) => { const b = +(m && m.bpm); if (b > 0) { tempo = b; sync(); } });

  /* 5. Un clip de Valley encima de la ventana: en qué pad está (fuera de los pads, en el elegido) */
  const padAt = (m) => { const el = document.elementFromPoint(m.x * innerWidth, m.y * innerHeight), c = el && el.closest('#kitbar .pad'); return c ? [...c.parentNode.children].indexOf(c) : App.pad; };
  const showPad = (i) => { document.querySelectorAll('#kitbar .pad').forEach((c, j) => c.classList.toggle('drop', j === i)); };
  J.backend.addEventListener('percu:over', (m) => showPad(m.on ? padAt(m) : -1));
  J.backend.addEventListener('percu:drop', (m) => { showPad(-1); const pad = padAt(m); sync(); send('percu:dropat', { pad }); });
  J.backend.addEventListener('percu:say', (m) => UI.toast(m.text));

  /* 6. Capas MUESTRA (audio propio): SampleBridge.js las lleva y las trae de Valley */

  /* 7. Nombre, tempo del proyecto y arranque */
  document.title = 'Percuspín';
  const top0 = UI.top.bind(UI);
  UI.top = function () {
    top0();
    const sub = document.querySelector('.brand .sub');
    if (sub && !/VALLEY/.test(sub.textContent)) sub.textContent = sub.textContent + ' · VALLEY S.';
  };
  const transport0 = UI.transport.bind(UI);
  UI.transport = function () {
    transport0();
    /* el BPM lo marca el proyecto: se ve, pero no se cambia aquí */
    document.querySelectorAll('#transport .num').forEach((el) => {
      if (el.firstChild && el.firstChild.textContent === 'BPM') { const c = el.cloneNode(true); c.title = 'Tempo del proyecto de Valley S.'; c.style.cursor = 'default'; el.replaceWith(c); }
    });
  };
  App.setBpm = () => {};
  const init0 = App.init.bind(App);
  App.init = () => samples.when(kit0, () => {
    init0();
    App.dirty = false; UI.top();
    lastSent = JSON.stringify(App.kit); lastPad = App.pad; ready = true; sync();
    send('percu:ready', {});
  });
})();
