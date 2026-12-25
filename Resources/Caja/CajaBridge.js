/* ══════════════════════════════════════════════════════════════════
   SURICAJA · la página dentro de Valley S.
   Valley S. añade este script al final de Suricaja.html cuando abre la ventana del instrumento Suricaja.
   La página sigue siendo la misma; aquí solo se cambia:
   - la caja con la que arranca: la de la pista;
   - el sonido: lo pone Valley (pasa por la pista y sus efectos), no el navegador. Los golpes de escucha (uno,
     la vuelta con el ritmo del estilo y el REDOBLE) los toca Valley con los mismos golpes que las notas MIDI;
   - el tempo: el del proyecto;
   - la suricata: se asoma también con cada nota MIDI.
   Fuera de Valley (sin window.__JUCE__) no hace nada.
   ══════════════════════════════════════════════════════════════════ */
(function () {
  const J = window.__JUCE__, D = J && J.initialisationData;
  if (!D || !D.kick || !D.kick.length || !J.backend) return;

  const first = (k, d) => (D[k] && D[k].length ? D[k][0] : d);
  const send = (id, o) => { try { J.backend.emitEvent(id, o || {}); } catch (e) { /* sin Valley */ } };
  /* JSON solo con ASCII (los acentos como \u00da): algunos puentes (WebKitGTK de JUCE) leen los mensajes como Latin-1 */
  const ascii = (js) => js.replace(/[\u007f-\uffff]/g, (c) => '\\u' + c.charCodeAt(0).toString(16).padStart(4, '0'));

  let K0 = null;
  try { K0 = JSON.parse(first('kick', 'null')); } catch (e) { K0 = null; }
  let tempo = +first('tempo', 0) || (K0 && K0.bpm) || 174;
  const preset0 = +first('preset', -1), follow0 = !!first('follow', false);
  if (K0) K0.bpm = tempo;

  /* 1. Arranca con la caja de la pista (no con la última que se usó en esta ventana) */
  const sget = Store.get.bind(Store);
  Store.get = (k, d) => {
    if (k === 'last' && K0) return B.pack(K0);
    if (k === 'cur') return preset0 >= 0 ? { src: 'f', i: preset0 } : null;
    return sget(k, d);
  };

  /* 2. El sonido lo pone Valley S.: el reloj es el de la página y cada golpe llega como evento */
  const clock = { get currentTime() { return performance.now() / 1000; }, state: 'running', resume() {}, sampleRate: 48000 };
  const vel = () => Math.max(1, Math.min(127, App.set.vel || 127)) / 127;
  const mask = (a) => (a || []).reduce((m, s) => m | (1 << s), 0);
  const pattern = () => {
    const K = App.K || {}, pat = B.PATTERNS[K.style] || B.PATTERNS[App.style] || B.PATTERNS.libre;
    return { on: !!Player.playing, snare: mask(pat.snare), kickSteps: mask(pat.kick), kick: !!App.set.kick, hat: !!App.set.hat, vel: vel() };
  };
  Object.assign(Player, {
    ctx: clock,
    ensure() { this.ctx = clock; return clock; },
    mk() { return null; },
    set() {}, setX() {}, setNote() {}, flushNotes() {}, mkHat() {}, mkKick() {}, fire() {}, aux() {}, tick() {},
    dest() { return null; },
    play() { if (this.playing) return; this.playing = true; sync(); sendPattern(true); UI.transport(); },
    stop() { if (!this.playing) return; this.playing = false; sendPattern(true); UI.transport(); },
    toggle() { if (this.playing) this.stop(); else this.play(); },
    once(tr) { sync(); send('kick:hit', { tr: tr || 0, vel: vel() }); },
    note(tr) { sync(); send('kick:hit', { tr: tr || 0, vel: vel() }); },
    roll() { sync(); send('kick:roll', {}); },
  });

  /* 3. Cada cambio de la caja va a Valley (como mucho cada 80 ms) */
  let lastSent = '', lastMon = '', lastPat = '', lastKeys = follow0, ready = false, turn = 0;   // turn: el último bombo que ha llegado de Valley
  function sendPattern(force) {
    const p = pattern(), key = JSON.stringify(p);
    if (force || (Player.playing && key !== lastPat)) { lastPat = key; send('kick:pattern', p); }
  }
  function sync() {
    const K = App.K; if (!ready || !K) return;
    if (K.bpm !== tempo) { K.bpm = tempo; App.touch(); UI.top(); UI.transport(); LCD.dirty = true; }
    const js = JSON.stringify(K);
    if (js !== lastSent) { lastSent = js; send('kick:k', { n: turn, json: ascii(js), preset: App.cur && App.cur.src === 'f' && !App.dirty ? App.cur.i : -1 }); }
    const band = App.set.monBand ? App.view.band : 0, mon = band + '|' + App.set.vol;
    if (mon !== lastMon) { lastMon = mon; send('kick:monitor', { band, vol: App.set.vol }); }
    sendPattern(false);
    /* TECLADO es el de la pista: con él, también las notas MIDI afinan la caja */
    if (lastKeys !== !!App.set.keys) { lastKeys = !!App.set.keys; send('kick:keys', { on: lastKeys }); }
  }
  setInterval(sync, 80);

  const samples = window.valleySamples(J.backend, send);

  /* 4. Lo que llega de Valley S. */
  J.backend.addEventListener('kick:hit', (h) => {
    const now = clock.currentTime; Player.last = now; Player.lastDur = (h && h.dur) || Player.lastDur || 0.4;
    LCD.hit(now, h && h.vel !== undefined ? +h.vel : 1);
  });
  J.backend.addEventListener('kick:setK', (m) => {
    let K = null; try { K = JSON.parse(m.json); } catch (e) { turn = m.n; return; }
    samples.when(K, () => {
      turn = m.n;
      K.bpm = tempo; App.cur = m.preset >= 0 ? { src: 'f', i: m.preset } : null;
      if (STYLE_ALL.includes(K.style)) App.style = K.style;
      App.setK(K, { silent: true, keepSel: !!m.sel }); App.dirty = false; lastSent = JSON.stringify(App.K);
      if (m.sel) { App.sel = K.parts.length - 1; App.tab = 'capas'; UI.partsAll(); }
      UI.top(); UI.presets(); UI.transport();
    });
  });
  J.backend.addEventListener('kick:tempo', (m) => { const b = +(m && m.bpm); if (b > 0) { tempo = b; sync(); } });
  J.backend.addEventListener('kick:keys', (m) => { lastKeys = !!(m && m.on); if (App.set.keys !== lastKeys) { App.set.keys = lastKeys; UI.transport(); } });
  J.backend.addEventListener('kick:state', (m) => { if (!!(m && m.loop) !== Player.playing) { Player.playing = !!(m && m.loop); UI.transport(); } });

  /* 5. Capas MUESTRA (audio propio): SampleBridge.js las lleva y las trae de Valley */

  /* 6. Nombre, tempo del proyecto y arranque */
  document.title = 'Suricaja';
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
  const init0 = App.init.bind(App);
  App.init = () => samples.when(K0, () => {
    init0();
    /* TECLADO es el de la pista, no el que quedó guardado en esta ventana */
    if (!!App.set.keys !== follow0) { App.set.keys = follow0; UI.transport(); }
    lastSent = JSON.stringify(App.K); ready = true; sync();
    send('kick:ready', {});
  });
})();
