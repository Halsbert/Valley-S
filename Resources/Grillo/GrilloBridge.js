/* ══════════════════════════════════════════════════════════════════
   GRILLO dentro de Valley S.
   Valley S. añade este script al final de Grillo.html cuando abre su ventana. Grillo sigue siendo el mismo; aquí
   solo se cambia:
   - el sonido: lo hace el instrumento de la pista (el mismo motor, en C++), no el navegador;
   - dónde se guarda: el proyecto, dentro del de Valley; las muestras, en su carpeta de Documentos;
   - quién manda: reproducir, tempo, metrónomo, MIDI, entrada de audio, deshacer y guardar son los de Valley;
   - la distribución: una más compacta, que cabe entera en la pantalla (en AJUSTES se puede volver a la original).
   Fuera de Valley (sin window.__JUCE__) no hace nada.
   ══════════════════════════════════════════════════════════════════ */
(function () {
  const J = window.__JUCE__;
  if (!J || !J.backend) return;

  const T0 = performance.now(), PAT = 16, MASTER = 32, GENERAL = 33, PARTS = 34;
  const send = (t, o) => { J.backend.emitEvent('grillo', Object.assign({}, o, { t })); };
  const get = (path) => fetch(path, { cache: 'no-store' });
  const fail = (e) => { console.error(e); send('error', { msg: String((e && e.stack) || e) }); };
  addEventListener('error', (e) => fail(e.error || e.message));
  addEventListener('unhandledrejection', (e) => fail(e.reason));
  /* JSON solo con ASCII: el puente de WebKitGTK lee los mensajes como Latin-1. El de Edge no lo necesita */
  const ascii = window.chrome && window.chrome.webview ? (s) => s : (s) => s.replace(/[\u007f-\uffff]/g, (c) => '\\u' + c.charCodeAt(0).toString(16).padStart(4, '0'));

  let V = null;        // lo que cuenta Valley al abrir
  let live = false;    // la página ya enseña el proyecto de la pista
  /* El tempo y el metrónomo son los de Valley. Los del proyecto de Grillo se conservan, sin usarlos */
  const host = { bpm: 120, metro: false }, own = { bpm: 120, metro: false };

  /* ── 1. El proyecto, por partes: 16 sonidos, 16 patrones, el master y lo demás ── */
  const known = [];    // el último texto de cada parte que conocen los dos
  let knownRest = '';  // el de «lo demás» sin el patrón elegido: cambiar de patrón no es un cambio que se deshaga
  const general = () => { const { sounds, patterns, master, ...g } = App.P; g.bpm = own.bpm; g.metro = own.metro; return g; };
  const partOf = (i) => (i < PAT ? App.P.sounds[i] : i < MASTER ? App.P.patterns[i - PAT] : i === MASTER ? App.P.master : general());
  const textOf = (i) => JSON.stringify(partOf(i));
  const restText = () => JSON.stringify(Object.assign(general(), { cur: 0 }));
  const remember = (i) => { known[i] = textOf(i); if (i === GENERAL) knownRest = restText(); };

  let open = false, idle = 0, pointer = false;   // open: hay cambios que se desharán juntos
  const touched = () => { open = true; clearTimeout(idle); idle = setTimeout(settle, 1500); };
  /* Lo grabado en directo no tiene un final claro: se da por terminado al rato de no cambiar nada */
  const settle = () => { if (!open) return; if (pointer || (UI.recArm && App.st && App.st.pl)) touched(); else App.commit(); };
  addEventListener('pointerdown', () => { pointer = true; }, true);
  for (const e of ['pointerup', 'pointercancel']) addEventListener(e, () => { pointer = false; }, true);
  /* Al irse a otra ventana de Valley: lo que se estaba escribiendo vale, y lo que haga allí se deshace aparte */
  addEventListener('blur', (e) => { if (e.target !== window) return; pointer = false; if (document.activeElement) document.activeElement.blur(); App.commit(); });

  function sendPart(i) {
    const json = textOf(i);
    if (json === known[i]) return;
    const undo = i !== GENERAL || restText() !== knownRest;
    remember(i);
    send('part', { i, json: ascii(json), undo });
    if (undo) touched();
  }
  function sendHost() {
    const P = App.P;
    if (P.bpm !== host.bpm) { host.bpm = P.bpm; send('tempo', { bpm: P.bpm }); showTempo(); touched(); }
    if (!!P.metro !== host.metro) { host.metro = !!P.metro; send('metro', { on: host.metro }); }
  }

  Object.assign(App, {
    flush() {
      if (live) {
        for (const i of this.dS) sendPart(i);
        for (const i of this.dPat) sendPart(PAT + i);
        if (this.dM) sendPart(MASTER);
        if (this.dG) { sendHost(); sendPart(GENERAL); }
      }
      this.dS.clear(); this.dPat.clear(); this.dM = this.dG = false;
    },
    commit() {
      if (!live) return;
      this.flush(); sendHost();
      for (let i = 0; i < PARTS; i++) sendPart(i);
      if (open) { open = false; clearTimeout(idle); send('commit'); }
    },
    undo() { this.commit(); send('undo'); this.msg('DESHACER'); },
    redo() { this.commit(); send('redo'); this.msg('REHACER'); },
    save() {}, dirty() {},
    play() { this.flush(); send('play'); },
    stop() { send('stop'); this.lastLane = null; },
    toggle() { this.flush(); send('toggle'); this.lastLane = null; },
    async factoryProject() { return (await (await get('/demo.json')).json()).project; },
  });

  const loadProject = App.loadProject;
  App.loadProject = async function (P, initial) {
    await loadProject.call(this, P, initial);
    if (initial) return;
    this.commit();
    if (P.sounds.some((s) => s.zones.length) && Math.abs(own.bpm - host.bpm) > 0.01) {
      const bpm = (b) => String(Math.round(b * 100) / 100).replace('.', ',');
      ask('Este proyecto de Grillo se hizo a ' + bpm(own.bpm) + ' BPM y Valley va a ' + bpm(host.bpm) + '.',
        { yes: 'PONER VALLEY A ' + bpm(own.bpm), no: 'DEJARLO', ok: () => { App.P.bpm = own.bpm; App.touchG(); App.commit(); } });
    }
  };

  const deleteSample = App.deleteSample;
  App.deleteSample = async function (id) {
    if (id.startsWith('fabrica-')) { this.msg('LAS DE FÁBRICA NO SE BORRAN'); return false; }
    return deleteSample.call(this, id);
  };

  /* ── 2. Lo que cambia fuera de la ventana: deshacer, los mandos de Valley, un control MIDI… ── */
  /* Copia src en dst sin cambiar los objetos: los mandos ya dibujados siguen apuntando a ellos */
  function merge(dst, src) {
    if (Array.isArray(src)) dst.length = src.length;
    else for (const k in dst) if (!(k in src)) delete dst[k];
    for (const k in src) {
      const a = dst[k], b = src[k];
      if (a && b && typeof a === 'object' && typeof b === 'object' && Array.isArray(a) === Array.isArray(b)) merge(a, b); else dst[k] = b;
    }
  }
  /* Lo que obliga a volver a dibujar el editor de un sonido; lo demás son valores de mandos que ya están */
  const shape = (s) => JSON.stringify([s.name, s.mode, s.zones, s.slices && s.slices.length, Math.round(s.p.engine || 0), Math.round(s.p.flt_type || 0),
    s.mods.map((m) => [m.id, m.type, m.on, m.host, m.expr, Math.round(m.p.shape || 0), m.routes.map((r) => r.to)]),
    s.fx.map((f) => [f.id, f.type, f.on, f.type === 'filter' ? Math.round(f.p.type) : 0])]);

  async function takeParts(list) {
    const before = list.map((i) => known[i]);
    const P2 = newProject();
    for (const [i, part] of await Promise.all(list.map(async (i) => [i, await (await get('/parte/' + i)).json()])))
      if (i < PAT) P2.sounds[i] = part; else if (i < MASTER) P2.patterns[i - PAT] = part; else if (i === MASTER) P2.master = part; else Object.assign(P2, part);
    App.normalizeProject(P2);
    for (const i of list) if (i < PAT) for (const z of P2.sounds[i].zones) await App.loadSample(z.sid);

    const P = App.P, selected = App.sel < 0 ? MASTER : App.sel, was = shape(App.snd()), cur = P.cur, edited = UI.lfoEd && UI.lfoEd.m.id;
    let redraw = false;
    list.forEach((i, n) => {
      if (known[i] !== before[n]) return;   // ha vuelto a cambiar aquí mientras llegaba: vale lo de aquí
      if (i === GENERAL) {
        const { sounds, patterns, master, bpm, metro, ...g } = P2;
        own.bpm = bpm; own.metro = metro;
        for (const k in g) if (P[k] && typeof P[k] === 'object') merge(P[k], g[k]); else P[k] = g[k];
      } else merge(partOf(i), i < PAT ? P2.sounds[i] : i < MASTER ? P2.patterns[i - PAT] : P2.master);
      remember(i);
      if (i !== selected && i >= PAT) redraw = true;
    });

    if (P.cur !== cur) { App.selStep = -1; if (!(App.st && App.st.pl)) App.playPat = P.cur; }
    if (App.selStep >= 0 && !App.stepAt(App.selStep)) App.selStep = -1;
    if (App.armed && !holderOf(App.armed.s).mods.some((m) => m.id === App.armed.id)) App.armed = null;
    if (UI.lfoEd && (UI.lfoEd.m.id !== edited || !holderOf(UI.lfoEd.si).mods.includes(UI.lfoEd.m))) { UI.lfoEd = null; UI._modalClose = null; UI.closeModal(); }
    if (redraw || shape(App.snd()) !== was) UI.renderAll();
    else { UI.updKnobs(true); UI.refreshRoutes(); UI.refreshPads(); UI.refreshKeys(); }
  }

  /* ── 3. Motor, base de datos, MIDI y archivos: los de Valley ── */
  let statusAt = 0;
  const clock = {
    state: 'running', resume() {},
    /* sigue entre dos estados del motor, pero no más: si Valley se para, también él */
    get currentTime() { const s = App.st; return s ? s.time / AU.sr + Math.min(0.1, (performance.now() - statusAt) / 1000) : 0; },
    decodeAudioData: (data) => new OfflineAudioContext(2, 1, AU.sr).decodeAudioData(data),
  };
  const input = () => {
    const [l, r] = (App.set.vIn || '0,1').split(',').map(Number);
    send('input', { on: !!AU.mic, l, r, gain: Math.pow(10, (App.set.inGain || 0) / 20) });
    send('monitor', { on: !!App.set.monitor });
  };
  Object.assign(AU, {
    async init() { this.ctx = clock; this.ready = true; },
    send(m) {
      if (m.t === 'init') {
        // El tempo y el metrónomo del proyecto se guardan aparte y se enseñan los de Valley
        own.bpm = m.p.bpm; own.metro = m.p.metro; m.p.bpm = host.bpm; m.p.metro = host.metro;
        for (let i = 0; i < PARTS; i++) if (live) sendPart(i); else remember(i);
      } else if (live && ['sel', 'on', 'off', 'punch', 'recarm', 'srec', 'monitor'].includes(m.t)) send(m.t, m);
    },
    async enableMic() {
      if (!V.inputs.length) { App.msg('VALLEY NO TIENE ENTRADA'); return false; }
      if (!this.mic) { this.mic = true; input(); App.msg('ENTRADA ACTIVA'); UI.refreshHeader(); }
      return true;
    },
    disableMic() { if (!this.mic) return; this.mic = null; input(); UI.refreshHeader(); },
    async restartMic() { if (this.mic) input(); },
  });

  /* Muestras y archivos van a Valley a trozos: un mensaje enorme pararía la ventana */
  const base64 = (blob) => new Promise((res, rej) => { const r = new FileReader(); r.onload = () => res(r.result.slice(r.result.indexOf(',') + 1)); r.onerror = () => rej(r.error); r.readAsDataURL(blob); });
  async function upload(blob, o) {
    const id = o.id || uid(), step = 393216;
    send('upload', Object.assign({}, o, { id, size: blob.size }));
    for (let a = 0; a < blob.size; a += step) send('data', { id, b64: await base64(blob.slice(a, a + step)) });
  }

  const infos = new Map();
  Object.assign(DB, {
    async open() { return true; },
    async all() { return V.samples; },
    async get(store, id) {
      if (store === 'kv') return JSON.stringify(V.project);
      if (store === 'meta') return App.lib.find((m) => m.id === id) || null;
      const r = await get('/muestra/' + encodeURIComponent(id)).catch(() => null);
      if (!r || !r.ok) return null;
      const buf = await r.arrayBuffer(), n = new DataView(buf).getUint32(8, true), two = new DataView(buf).getUint32(12, true) > 1;
      return { id, L: new Float32Array(buf, 16, n), R: two ? new Float32Array(buf, 16 + 4 * n, n) : null };
    },
    async put(store, v) {
      if (store === 'meta') infos.set(v.id, v);
      else if (store === 'data') {
        const info = infos.get(v.id); infos.delete(v.id);
        await upload(new Blob(v.R ? [v.L, v.R] : [v.L]), { id: v.id, what: 'sample', info: ascii(JSON.stringify(info)), sr: info.sr, stereo: !!v.R });
      }
    },
    async del(store, id) { if (store === 'data') send('delete', { id }); },
  });

  Object.assign(MIDI, {
    async init() {},
    learn(ref) {
      this.learnRef = this.learnRef ? null : ref;
      if (this.learnRef) send('learn', { s: ref.s, id: ref.id }); else send('unlearn');
      App.msg(this.learnRef ? 'MUEVE UN CONTROL MIDI' : 'APRENDIZAJE CANCELADO');
    },
  });

  LIB.play = (id) => { LIB.src = id; send('audition', { id }); };
  LIB.stop = () => { if (LIB.src) { LIB.src = null; send('audition', { id: '' }); } };

  /* Guardar pregunta dónde, y Valley avisa cuando está hecho: el aviso del original saldría antes de tiempo */
  let quiet = false;
  App.msg = (t) => { if (!quiet) LV.message(t); };
  IO.dl = (blob, name) => { upload(blob, { what: 'file', name }).catch(fail); quiet = true; setTimeout(() => { quiet = false; }, 0); };

  /* ── 4. Lo que llega de Valley ── */
  let queue = Promise.resolve();
  const later = (f) => { queue = queue.then(f).catch(fail); };
  const samplesOf = (b64) => { const s = atob(b64), a = new Uint8Array(s.length); for (let i = 0; i < s.length; i++) a[i] = s.charCodeAt(i); return new Float32Array(a.buffer); };
  /* Un clip de Valley encima de la ventana: en qué pad está (-1: en ninguno) */
  const padAt = (m) => { const el = document.elementFromPoint(m.x * innerWidth, m.y * innerHeight), p = el && el.closest('.pad'); return p ? +p.dataset.i : -1; };
  const showPad = (i) => { for (const p of $$('.pad')) p.classList.toggle('drop', +p.dataset.i === i); };
  const on = {
    over: (m) => showPad(m.on ? padAt(m) : -1),
    drop: (m) => { showPad(-1); App.commit(); send('dropat', { i: padAt(m) }); },
    parts: (m) => later(() => takeParts(m.list)),
    lib: () => later(async () => {
      App.lib = await (await get('/muestras.json')).json();
      for (const s of App.P.sounds) for (const z of s.zones) await App.loadSample(z.sid);
      UI.refreshLibrary(); UI.refreshKeys();
    }),
    sel: (m) => App.select(m.i),
    bpm: (m) => { host.bpm = App.P.bpm = m.bpm; showTempo(); },
    metro: (m) => { host.metro = App.P.metro = m.on; UI.refreshTransport(); },
    recarm: (m) => { UI.recArm = m.on; UI.refreshTransport(); },
    sr: (m) => { AU.sr = m.sr; },
    inputs: (m) => { V.inputs = m.list; if (AU.mic) input(); },
    noinput: () => { AU.mic = null; UI.refreshHeader(); App.recStop(); App.msg('VALLEY NO TIENE ENTRADA'); },
    msg: (m) => App.msg(m.msg),
    learned: () => { MIDI.learnRef = null; },
    // El motor ya los tiene; de aquí van al proyecto
    recstep: (m) => { App.onEngine(m); App.markPat(m.pi); },
    recfx: (m) => { App.onEngine(m); App.markPat(m.pi); },
    recdata: (m) => App.onEngine({ t: 'recdata', L: samplesOf(m.l), R: samplesOf(m.r) }),
    recend: (m) => App.onEngine(m),
  };
  J.backend.addEventListener('grillo', (m) => { if (live && m && on[m.t]) on[m.t](m); });
  J.backend.addEventListener('grillo:st', (text) => {
    if (!live) return;
    const d = JSON.parse(text); statusAt = performance.now();
    if (d.pl && (d.cur !== App.playPat || d.ci !== App.ci)) App.onEngine({ t: 'pat', cur: d.cur, ci: d.ci });
    App.onEngine(d);
  });

  /* ── 5. Preguntas ──
     Las del navegador paran la página y no se parecen a Grillo. Aquí la primera vez se contesta que no y se enseña la
     pregunta; al aceptar, se repite la misma orden con la respuesta ya puesta. */
  let last = null, answer = null, asking = null;
  for (const type of ['click', 'dblclick']) addEventListener(type, (e) => { last = { type, target: e.target }; }, true);
  const again = (order, value) => { answer = { value }; try { order.target.dispatchEvent(new MouseEvent(order.type, { bubbles: true, cancelable: true })); } finally { answer = null; } };
  const unask = () => { if (asking) { asking.shade.remove(); asking = null; } };
  function ask(text, o) {
    unask();
    const field = o.value != null ? h('input', { class: 'search', value: o.value, spellcheck: false }) : null;
    const ok = () => { unask(); o.ok(field ? field.value : true); };
    const shade = h('div', { class: 'shade vask', onpointerdown: (e) => { if (e.target === shade) unask(); } },
      h('div', { class: 'modal' }, h('div', { class: 'mdb' }, h('p', null, text), field,
        h('div', { class: 'zf' }, UI.key(o.no || 'CANCELAR', { cls: 'sm', on: unask }), UI.key(o.yes || 'ACEPTAR', { cls: 'sm pri', on: ok })))));
    $('#ov').append(shade); asking = { shade, ok };
    if (field) { field.focus(); field.select(); } else if (document.activeElement) document.activeElement.blur();
  }
  window.confirm = (text) => { if (answer) return answer.value; const order = last; ask(text, { ok: () => again(order, true) }); return false; };
  window.prompt = (text, value) => { if (answer) return answer.value; const order = last; ask(text, { value: value == null ? '' : value, ok: (v) => again(order, v) }); return null; };

  /* ── 6. Teclado: las de guardar y deshacer son de Valley, y las del navegador no hacen nada ── */
  addEventListener('keydown', (e) => {
    const stop = () => { e.preventDefault(); e.stopImmediatePropagation(); };
    const ctrl = (e.ctrlKey || e.metaKey) && !e.altKey, k = e.key.toLowerCase();
    if (/^f([3567]|10|12)$/.test(k) || (ctrl && 'defghjklnoprtuw+-0='.includes(k))) return stop();
    if (ctrl && k === 's') { stop(); if (document.activeElement) document.activeElement.blur(); App.commit(); send('save'); return undefined; }
    if (asking) {
      if (k === 'escape') { stop(); unask(); } else if (k === 'enter') { stop(); asking.ok(); } else if (KEYS.typing(e)) e.stopImmediatePropagation(); else stop();
    }
    return undefined;
  }, true);
  addEventListener('contextmenu', (e) => e.preventDefault());
  addEventListener('wheel', (e) => { if (e.ctrlKey) e.preventDefault(); }, { passive: false, capture: true });

  /* ── 7. Distribución compacta ── */
  const WIDTH = 1422, HEIGHT = 760, compact = () => App.set.layout !== 'original';
  document.head.append(h('style', null, `
#power { display: none; }
.shade { grid-template-rows: minmax(0, 1fr); }
.vask { z-index: 20; } .vask .modal { min-width: 340px; max-width: 460px; } .vask p { margin: 0 0 12px; font-size: 11px; line-height: 1.5; } .vask .search { width: 100%; }
.vtabs { display: flex; gap: 4px; }
.vtabs button { height: 26px; padding: 0 13px; border: 0; border-radius: 6px; background: var(--board3); color: var(--silk-d); font: 700 9.5px var(--mono); letter-spacing: .1em; cursor: pointer; box-shadow: inset 0 0 0 1px var(--line); }
.vtabs button:hover { color: var(--silk); } .vtabs button.on { background: var(--accent); color: #fff; }
.vsync { font: 700 9px var(--mono); letter-spacing: .08em; color: var(--silk-d); white-space: nowrap; } .vsync b { color: var(--accent2); }
body:not(.vc) .vtabs, body:not(.vc) .vsync { display: none; }

body.vc #root { min-width: 0; grid-template-columns: 352px minmax(0, 1fr); grid-template-rows: 38px minmax(0, 1fr) repeat(4, auto); gap: 7px 12px; padding: 8px 12px 12px; }
body.vc #main, body.vc #seq, body.vc .sleft { display: contents; }
body.vc #hdr { grid-column: 1 / 3; grid-row: 1; height: 38px; gap: 14px; padding-bottom: 5px; }
body.vc .logo svg { width: 38px; height: 25px; } body.vc .bt b { font-size: 15px; } body.vc .bt i { display: none; }
body.vc #hdr .key { height: 24px; } body.vc .transport .key { min-width: 34px; }
body.vc #pname, body.vc .tempo, body.vc #bStop, body.vc #bMet, body.vc #bUndo, body.vc #bRedo, body.vc .io .ml, body.vc #mOut { display: none; }
body.vc #swingK .kn { flex-direction: row; width: auto; gap: 5px; } body.vc #swingK .kn svg { width: 26px; height: 26px; }

body.vc #left { grid-column: 1; grid-row: 2; gap: 8px; }
body.vc .lcdwrap { zoom: .765; } body.vc .lcdlbl { display: none; } body.vc .lcdwrap { padding-bottom: 9px; }
body.vc #fkeys { grid-template-columns: 1.25fr .8fr 1fr 1.1fr; } body.vc #fkeys .key:nth-child(n+5) { display: none; }
body.vc #pads { flex: 1; min-height: 0; grid-auto-rows: minmax(0, 1fr); gap: 7px; }
body.vc .pad { gap: 5px; min-height: 0; } body.vc .padkey { flex: 1; height: auto; min-height: 0; padding: 5px 7px; } body.vc .pv { max-width: 100%; }

body.vc #editor { grid-column: 2; grid-row: 2; display: grid; grid-template-columns: minmax(0, 1.17fr) minmax(0, 1fr); grid-template-rows: auto auto auto minmax(0, 1fr); gap: 6px 8px; overflow: hidden; padding: 0; }
body.vc #editor:has(.m-out) { grid-template-rows: auto auto minmax(0, 1fr); }
body.vc #editor > .edtop, body.vc #editor > .row { grid-column: 1 / 3; } body.vc #editor > .row { flex-wrap: nowrap; }
body.vc .m-smp, body.vc .m-osc { flex: 0 0 auto; } body.vc .m-eng { flex: 1 1 0; } body.vc .m-eng .mb { flex-wrap: nowrap; max-width: none; }
body.vc .m-eng .note { flex: 1 1 0; min-width: 0; max-width: 220px; margin: 6px; }
body.vc #editor > .row:has(> .m-mods) { grid-column: 1; min-height: 0; } body.vc #editor > .row:has(> .m-fx) { grid-column: 2; min-height: 0; }
body.vc .m-mods, body.vc .m-fx { min-height: 0; padding: 5px 8px; } body.vc .m-mods .mb, body.vc .m-fx .mb { flex: 1; min-height: 0; flex-wrap: nowrap; }
body.vc .mh:has(> .add) { margin-bottom: 3px; } body.vc .mh .add { height: 20px; }
body.vc .mlist, body.vc .flist { width: 100%; height: 100%; padding-bottom: 3px; } body.vc .mlist::-webkit-scrollbar, body.vc .flist::-webkit-scrollbar { height: 6px; }
body.vc .mcard { padding: 4px 8px 5px; gap: 3px; }
body.vc .row > .m-arp, body.vc .row > .m-out { flex: 0 1 auto; }

body.vc #editor > .lanes { grid-column: 1 / 3; min-height: 0; background: var(--board2); border-radius: 10px; box-shadow: inset 0 0 0 1px var(--line); padding: 8px; }
body.vc[data-tab=mod] .lanes { display: none; }
body.vc[data-tab=auto] #editor > .row:has(> .m-mods), body.vc[data-tab=auto] #editor > .row:has(> .m-fx) { display: none; }

body.vc .sbar { grid-column: 1 / 3; grid-row: 3; } body.vc .tbar { grid-column: 1 / 3; grid-row: 4; }
body.vc .keys { grid-column: 1 / 3; grid-row: 5; } body.vc .steps { grid-column: 1 / 3; grid-row: 6; }
body.vc .sright { display: none; }
body.vc.paso .sright { display: flex; grid-column: 1; grid-row: 2; align-self: end; height: var(--pads, 236px); z-index: 3; } body.vc.paso #pads { visibility: hidden; }
`));

  const showTempo = () => { const b = $('.vsync b'); if (b) b.textContent = App.P.bpm.toFixed(1).replace(/\.0$/, '').replace('.', ',') + ' BPM'; };
  const setTab = (tab) => {
    document.body.dataset.tab = tab;
    $$('.vtabs button').forEach((b) => b.classList.toggle('on', b.dataset.k === tab));
  };

  const fit = UI.fit;
  UI.fit = function () {
    document.body.classList.toggle('vc', compact());
    if (!compact()) { fit.call(this); return; }
    const z = window.UISCALE = Math.min(innerWidth / WIDTH, innerHeight / HEIGHT);
    document.body.classList.remove('scroll');
    for (const id of ['#root', '#ov']) Object.assign($(id).style, { zoom: z, width: innerWidth / z + 'px', height: innerHeight / z + 'px' });
    if (this.built) this.resizeCanvases();
  };

  const buildHeader = UI.buildHeader;
  UI.buildHeader = function () {
    const hdr = buildHeader.call(this);
    hdr.querySelector('.brand').after(
      h('div', { class: 'vtabs' }, [['mod', 'MODULACIÓN Y EFECTOS'], ['auto', 'AUTOMATIZACIÓN']].map(([k, t]) => h('button', { 'data-k': k, onclick: () => setTab(k) }, t))),
      hdr.querySelector('.transport'), h('span', { class: 'vsync', title: 'Reproducir, tempo y posición son los de Valley' }, 'SIGUE A VALLEY · ', h('b')));
    return hdr;
  };

  /* Los carriles de automatización van en el sitio de los moduladores y los efectos */
  let lanes = null;
  const placeLanes = () => {
    const fresh = $('#seq .lanes');
    if (fresh) { if (lanes) lanes.remove(); lanes = fresh; }
    if (lanes && compact()) $('#editor').append(lanes);
  };
  const renderEditor = UI.renderEditor, renderSeq = UI.renderSeq, addLane = UI.addLane, refreshStepEdit = UI.refreshStepEdit;
  UI.renderEditor = function () { renderEditor.call(this); placeLanes(); };
  UI.renderSeq = function () { renderSeq.call(this); placeLanes(); };
  UI.addLane = function (ref) { addLane.call(this, ref); setTab('auto'); };
  /* Y el editor de paso, en el de los pads mientras hay un paso elegido */
  UI.refreshStepEdit = function () {
    refreshStepEdit.call(this);
    document.body.style.setProperty('--pads', $('#pads').offsetHeight + 'px');
    document.body.classList.toggle('paso', App.sel >= 0 && App.selStep >= 0);
  };
  /* La rueda sobre los huecos de estas listas las mueve de lado */
  addEventListener('wheel', (e) => { const l = !e.defaultPrevented && e.target.closest && e.target.closest('.mlist, .flist'); if (l) l.scrollLeft += e.deltaY; }, { passive: true });

  /* En un monitor de 144 Hz se dibujaba 144 veces por segundo, y era el doble de trabajo para verse igual */
  const frame = UI.frame;
  let drawn = 0;
  UI.frame = function (t) {
    if (t - drawn < 13) { requestAnimationFrame((x) => this.frame(x)); return; }
    drawn = t; frame.call(this, t);
  };

  UI.refreshUndo = () => {};   // lo que se puede deshacer lo sabe Valley

  /* ── 8. Macros: el número con el que se mueven y se automatizan desde Valley ── */
  const macros = () => [App.P.master, ...App.P.sounds].flatMap((s) => s.mods.filter((m) => m.type === 'macro'));
  const newMod0 = window.newMod;
  window.newMod = (type, id) => {
    const m = newMod0(type, id);
    if (type === 'macro') for (let n = 1; n <= 16; n++) if (!macros().some((x) => x.host === n)) { m.host = n; break; }
    return m;
  };
  const modCard = UI.modCard;
  UI.modCard = function (si, snd, m) {
    const card = modCard.call(this, si, snd, m);
    if (m.type === 'macro') {
      const c = this.chip({ label: 'VALLEY', opts: ['NO', ...Array.from({ length: 16 }, (_, i) => 'MACRO ' + (i + 1))], get: () => m.host || 0, set: (v) => { m.host = v; App.touchS(si); } }).el;
      c.title = 'El número con el que esta macro se mueve y se automatiza desde Valley';
      card.querySelector('.mctl').append(c);
    }
    return card;
  };

  /* Cualquier mando se automatiza también en la pista de Valley. DISPARO, no: obliga a rehacer el sonido */
  const knobMenu = UI.knobMenu;
  UI.knobMenu = function (e, k) {
    const ref = k.o.ref, menu = this.menu;
    if (!ref || /\.trig$/.test(ref.id)) { knobMenu.call(this, e, k); return; }
    this.menu = function (ev, items) {
      const at = items.findIndex((x) => x.t === 'Automatizar en este patrón');
      items.splice(at, 0, { t: 'Automatizar en Valley', f: () => { App.commit(); send('automate', { s: ref.s, id: ref.id }); App.msg('SE VE EN LA PISTA DE VALLEY'); } });
      return menu.call(this, ev, items);
    };
    try { knobMenu.call(this, e, k); } finally { this.menu = menu; }
  };

  /* ── 9. Archivo, ajustes y ayuda ── */
  UI.fileMenu = function (e) {
    this.menu(e, [{ h: 'PROYECTO DE GRILLO' },
      { t: 'Nuevo proyecto vacío', f: () => IO.newEmpty() }, { t: 'Nuevo desde la demo', f: () => IO.newDemo() },
      { t: 'Abrir .grillo…', f: () => IO.open() }, { t: 'Guardar como .grillo…', f: () => IO.save() }, { t: 'Exportar MIDI…', f: () => IO.exportMidi() },
      { h: 'MUESTRAS' }, { t: 'Importar audios a la biblioteca…', f: () => LIB.importDialog() }]);
  };
  UI.settings = function () {
    const S = App.set, save = () => localStorage.setItem('grillo.set', JSON.stringify(S));
    const row = (label, ctl, hint) => h('div', { class: 'srow' }, h('label', null, label), h('div', { class: 'sctl' }, ctl), hint ? h('p', { class: 'note sm' }, hint) : null);
    const seg = (opts, value, set) => { const el = h('div', { class: 'seg' }); const draw = () => { el.textContent = ''; opts.forEach(([v, t]) => el.append(h('button', { class: value() === v ? 'on' : '', onclick: () => { set(v); save(); draw(); } }, t))); }; draw(); return el; };
    const names = V.inputs, ins = names.slice(0, -1).map((n, i) => [i + ',' + (i + 1), n + ' + ' + names[i + 1]]).filter((_, i) => i % 2 === 0).concat(names.map((n, i) => [i + ',' + i, n]));
    const inSel = h('select', { onchange: (e) => { S.vIn = e.target.value; save(); AU.restartMic(); } }, ins.map(([v, t]) => h('option', { value: v, selected: v === (S.vIn || '0,1') }, t)));
    this.modal('AJUSTES', h('div', { class: 'settings' },
      h('div', { class: 'scol' },
        h('h4', null, 'ASPECTO'),
        row('Tema', seg([['grafito', 'GRAFITO'], ['verde', 'VERDE PCB'], ['hueso', 'HUESO']], () => S.theme, (v) => { S.theme = v; this.applyTheme(); this.refreshPads(); this.refreshKeys(); })),
        row('Distribución', seg([['compacta', 'COMPACTA'], ['original', 'ORIGINAL']], () => (compact() ? 'compacta' : 'original'), (v) => { S.layout = v; this.fit(); this.renderAll(); }), 'La compacta cabe entera en la ventana. La original necesita una pantalla grande.'),
        h('h4', null, 'ENTRADA DE AUDIO'),
        row('Entrada', names.length ? inSel : h('p', { class: 'note' }, 'Valley no tiene ninguna entrada abierta. Se elige en sus ajustes de audio.')),
        row('Ganancia de entrada', seg([[-6, '-6 dB'], [0, '0 dB'], [6, '+6'], [12, '+12'], [18, '+18']], () => S.inGain || 0, (v) => { S.inGain = v; AU.restartMic(); })),
        row('Escuchar la entrada', seg([[false, 'NO'], [true, 'SÍ']], () => !!S.monitor, (v) => { S.monitor = v; send('monitor', { on: v }); }), 'Con altavoces puede acoplarse: mejor con auriculares.')),
      h('div', { class: 'scol' },
        h('h4', null, 'GRABACIÓN DE MUESTRAS'),
        row('Fuente', seg([[0, 'MICRO / ENTRADA'], [1, 'REMUESTREO (MASTER)']], () => S.recSrc, (v) => { S.recSrc = v; })),
        row('Canales', seg([[false, 'ESTÉREO'], [true, 'MONO']], () => !!S.recMono, (v) => { S.recMono = v; }), 'En mono, si solo entra señal por un lado se usa ese lado; si no, se mezclan los dos.'),
        row('Empezar al detectar sonido', seg([[0, 'NO'], [-50, '-50 dB'], [-40, '-40'], [-30, '-30'], [-20, '-20']], () => S.recThr, (v) => { S.recThr = v; })),
        row('Recortar silencios', seg([[true, 'SÍ'], [false, 'NO']], () => !!S.trim, (v) => { S.trim = v; })),
        row('Normalizar volumen', seg([[true, 'SÍ'], [false, 'NO']], () => !!S.norm, (v) => { S.norm = v; })),
        row('Trocear al cargar (modo troceado)', seg([[true, 'SÍ'], [false, 'NO']], () => !!S.slice, (v) => { S.slice = v; })),
        h('h4', null, 'DATOS'),
        h('p', { class: 'note sm' }, 'El proyecto de Grillo va dentro del de Valley, con las muestras que usa. La biblioteca está en Documentos, en la carpeta de Valley.'))), { cls: 'wide' });
  };
  const help = UI.help;
  UI.help = function () {
    help.call(this);
    const text = { Espacio: 'Reproducir / parar Valley', M: 'Metrónomo de Valley', 'Ctrl+Z / Ctrl+Y': 'Deshacer / rehacer en Valley', 'Ctrl+S / Ctrl+O': 'Guardar el proyecto de Valley' };
    for (const d of $$('.help .kbd div')) { const k = d.firstChild; if (text[k.textContent]) d.lastChild.textContent = text[k.textContent]; if (k.textContent === 'Ctrl+S / Ctrl+O') k.textContent = 'Ctrl+S'; }
    $('.help .hcol').prepend(h('div', { class: 'hsec' }, h('h4', null, 'EN VALLEY'), [
      'Grillo suena por su pista y va con Valley: al darle a reproducir, los patrones siguen su tempo, su posición y su bucle. Las notas MIDI de la pista tocan el sonido elegido.',
      'Todo se puede automatizar en la pista de Valley: clic derecho en un mando → Automatizar en Valley, o elígelo en el menú de la pista. Con el modo automatización encendido y sonando, lo que muevas aquí se graba.',
      'En AUTOMATIZACIÓN, los carriles son del patrón y se repiten con él. Si un mando tiene los dos, manda el del patrón.',
      'Clic derecho en un mando → Aprender MIDI CC: lo mueve el control que toques en Valley.',
    ].map((t) => h('p', null, t))));
  };

  /* ── 10. Arranque ── */
  (async () => {
    V = await (await get('/valley.json')).json();
    AU.sr = V.sr; host.bpm = V.bpm; host.metro = V.metro; UI.recArm = V.recording;
    setTab('mod');
    await App.boot();
    $('#power').remove();
    live = true;
    setTab('mod'); showTempo();
    App.select(V.selected);
    send('ready', { ms: Math.round(performance.now() - T0) });
  })().catch(fail);
})();
