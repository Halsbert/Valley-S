/* ══════════════════════════════════════════════════════════════════
   Capas MUESTRA de Kickopotamus, Suricaja y Percuspín dentro de Valley S. (va antes del puente de cada uno)
   - Un audio cargado en la página (soltándolo o con MUESTRA) se manda a Valley, que lo guarda y lo toca.
   - Un audio que llega de Valley (un clip arrastrado, un proyecto abierto) se le pide a Valley.
   Los dos calculan con las mismas muestras, así que lo que se ve es lo que suena.
   ══════════════════════════════════════════════════════════════════ */
window.valleySamples = function (backend, send) {
  const add0 = IO.register.bind(IO);
  const base64 = (blob) => new Promise((res, rej) => { const r = new FileReader(); r.onload = () => res(r.result.slice(r.result.indexOf(',') + 1)); r.onerror = () => rej(r.error); r.readAsDataURL(blob); });

  /* a trozos: un mensaje enorme pararía la ventana */
  async function upload(id, s) {
    const two = !!s.R && s.R !== s.L, blob = new Blob(two ? [s.L, s.R] : [s.L]), step = 393216;
    send('kick:upload', { id, sr: s.sr, stereo: two, size: blob.size });
    for (let a = 0; a < blob.size; a += step) send('kick:data', { id, b64: await base64(blob.slice(a, a + step)) });
  }
  IO.register = (id, s) => { add0(id, s); upload(id, s).catch((e) => console.error(e)); };

  /* el hilo de cálculo de la página arranca con las que ya haya */
  const init = App.initWorkers ? 'initWorkers' : 'initWorker', worker0 = App[init].bind(App);   // Percuspín tiene varios
  App[init] = () => { worker0(); for (const w of [].concat(App.wk || [])) if (w) for (const id in App.samples) w.postMessage({ t: 'sample', id, smp: App.samples[id] }); };

  const tried = new Map();   // las que Valley no tenía: no se piden otra vez hasta pasado un rato
  const partsOf = (K) => (K && K.pads ? K.pads.flatMap((p) => (p.snd && p.snd.parts) || []) : (K && K.parts) || []);   // de un sonido o de un kit entero
  const missing = (K) => [...new Set(partsOf(K).filter((p) => p.type === 'muestra' && p.smp && p.smp.id && !App.samples[p.smp.id]).map((p) => p.smp.id))]
    .filter((id) => !(performance.now() - tried.get(id) < 3000));
  async function fetchOne(id) {
    tried.set(id, performance.now());
    const r = await fetch('/muestra/' + encodeURIComponent(id), { cache: 'no-store' }); if (!r.ok) return;
    const buf = await r.arrayBuffer(), v = new DataView(buf), n = v.getUint32(24, true), two = v.getUint32(28, true) > 1;
    const L = new Float32Array(buf.slice(32, 32 + 4 * n)), R = two ? new Float32Array(buf.slice(32 + 4 * n, 32 + 8 * n)) : L;
    add0(id, { sr: v.getFloat64(0, true), f0: v.getFloat64(8, true), peak: v.getFloat64(16, true), L, R });
  }
  /* hace f cuando estén las muestras de K: ya mismo si no falta ninguna */
  function when(K, f) {
    const ids = missing(K); if (!ids.length) { f(); return; }
    Promise.all(ids.map((id) => fetchOne(id).catch((e) => console.error(e)))).then(f);
  }
  /* también para los presets propios que lleven una */
  if (App.setKit) {
    const setKit0 = App.setKit.bind(App), setSound0 = App.setSound.bind(App);
    App.setKit = (kit, o) => when(kit, () => setKit0(kit, o));
    App.setSound = (i, K, o) => when(K, () => setSound0(i, K, o));
  } else {
    const setK0 = App.setK.bind(App);
    App.setK = (K, o) => when(K, () => setK0(K, o));
  }

  /* un clip de Valley por encima de la ventana */
  backend.addEventListener('kick:over', (m) => { const el = document.querySelector('#partsm'); if (el) el.classList.toggle('drop', !!(m && m.on)); });
  return { when };
};
