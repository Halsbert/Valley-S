// Presets de fábrica de Suricaja: se generan con el propio motor de la página (estilo × familia × modificador),
// se equilibran con B.finish y se guardan empaquetados dentro de la página, en <script id="presets">.
// Uso: node Tests/Caja/build_presets.js Resources/Caja/Suricaja.html [--solo <estilo>] [--informe <archivo.tsv>] [--no-escribir] [--hilos N] [--json <archivo>]
//   --hilos N   reparte los estilos en N procesos (un estilo por proceso) y junta el resultado en el orden de siempre
//   --json      guarda los presets empaquetados en un archivo aparte (lo usan los procesos de --hilos)
// Cada familia usa una semilla fija (sale de su nombre), así que repetirlo da los mismos presets si no cambia el motor.
const fs = require('fs'), vm = require('vm'), path = require('path'), os = require('os'), cp = require('child_process');
const args = process.argv.slice(2), file = args[0], opt = (k) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : null; };
let html = fs.readFileSync(file, 'utf8');
const ds = html.indexOf('<script id="dsp">'), de = html.indexOf('</script>', ds);
const ctx = { console, Float32Array, Float64Array, Int32Array, Uint8Array, Uint32Array, Int16Array, Map, Math, JSON, Date, ArrayBuffer, DataView };
vm.createContext(ctx); vm.runInContext(html.slice(html.indexOf('>', ds) + 1, de), ctx);
const B = ctx.B;
const HEAD = ['estilo', 'preset', 'capas', 'efectos', 'ms', 'pico', 'rms', 'cresta', 'sub', 'graves', 'medios', 'agudos', 'nota', 'largo_s', 'flojo_db', 'var_db', 'recortes'].join('\t');
const solo = opt('--solo'), hilos = Math.max(1, parseInt(opt('--hilos') || '1', 10) || 1);

/* escribe la lista de presets dentro de la página */
const embed = (out) => {
  const pi = html.indexOf('<script id="presets" type="application/json">'), pe = html.indexOf('</script>', pi);
  html = html.slice(0, pi) + '<script id="presets" type="application/json">' + JSON.stringify(out) + html.slice(pe);
  fs.writeFileSync(file, html); console.log('escrito en', file);
};

if (hilos > 1 && !solo) {
  /* en paralelo: un proceso por estilo, como mucho «hilos» a la vez */
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'suricaja-')), t0 = Date.now(), ids = B.STYLE_IDS.slice(), done = {};
  let next = 0, running = 0, failed = false;
  const start = () => {
    while (running < hilos && next < ids.length) {
      const sid = ids[next++]; running++;
      const ch = cp.spawn(process.execPath, [__filename, file, '--solo', sid, '--no-escribir', '--json', path.join(tmp, sid + '.json'), '--informe', path.join(tmp, sid + '.tsv')], { stdio: ['ignore', 'pipe', 'inherit'] });
      let log = ''; ch.stdout.on('data', (d) => { log += d; });
      ch.on('close', (code) => { running--; if (code) { failed = true; console.log('FALLO en', sid, code); } process.stdout.write(log.trim().split('\n').pop() + '  [' + sid + ']\n'); done[sid] = true; if (Object.keys(done).length === ids.length) finish(); else start(); });
    }
  };
  const finish = () => {
    if (failed) { process.exitCode = 1; return; }
    const out = [], rows = [HEAD];
    for (const sid of ids) { out.push(...JSON.parse(fs.readFileSync(path.join(tmp, sid + '.json'), 'utf8'))); rows.push(...fs.readFileSync(path.join(tmp, sid + '.tsv'), 'utf8').trim().split('\n').slice(1)); }
    console.log('presets', out.length, 'en', ((Date.now() - t0) / 1000).toFixed(1), 's con', hilos, 'procesos');
    if (opt('--informe')) fs.writeFileSync(opt('--informe'), rows.join('\n') + '\n');
    if (!args.includes('--no-escribir')) embed(out);
    fs.rmSync(tmp, { recursive: true, force: true });
  };
  start();
} else {
  const render = (K, o) => B.renderKick(K, Object.assign({ sr: 48000 }, o || {}));
  const out = [], rows = [HEAD];
  let worst = null, nan = 0; const t0 = Date.now();
  const bad = (x) => { for (let i = 0; i < x.length; i++) if (!isFinite(x[i])) return true; return false; };
  for (const sid of B.STYLE_IDS) {
    if (solo && sid !== solo) continue;
    const st = B.STYLES[sid];
    st.arch.forEach((ar, ai) => {
      const seed = (B.hash(sid + '|' + ar[0]) % 999999937) + 1;
      for (const mod of [null].concat(st.mods)) {
        const t = Date.now(), K = B.generate(sid, seed, mod ? { arch: ai, mod } : { arch: ai }), r = B.finish(K, render), ms = Date.now() - t;
        const a = B.analyze(r.outL, r.outR, r.sr);
        /* un golpe flojo (velocidad 40) y una variante: que no salga nada raro */
        const soft = render(K, { lvl: B.velLevel(40 / 127, K.toque.curva), ref: r.ref }), v2 = render(K, { vari: 2, ref: r.ref });
        if (bad(r.outL) || bad(r.outR) || bad(soft.outL) || bad(v2.outL)) { nan++; console.log('NaN en', sid, K.name); }
        const pk = (x) => B.g2db(Math.max(B.peak(x.outL), B.peak(x.outR)));
        rows.push([st.name, K.name, K.parts.map((p) => B.ENG[p.type].short).join(' '), K.fx.map((f) => f.type).join(' '), ms, a.peakDb.toFixed(1), a.rmsDb.toFixed(1), a.crest.toFixed(1),
          a.sub.toFixed(3), a.lowmid.toFixed(3), a.mid.toFixed(3), a.high.toFixed(3), a.f0 ? B.noteName(a.note, 4) : '-', (r.n / r.sr).toFixed(2), (pk(soft) - pk(r)).toFixed(1), (pk(v2) - pk(r)).toFixed(1), r.clips].join('\t'));
        if (!worst || ms > worst[1]) worst = [K.name, ms];
        out.push(B.pack(K));
      }
    });
    if (!solo) process.stdout.write(st.name + ' ');
  }
  console.log((solo ? '' : '\n') + 'presets', out.length, 'en', ((Date.now() - t0) / 1000).toFixed(1), 's · el más lento', worst && worst[0], worst && worst[1] + ' ms', '· NaN', nan);
  if (nan) process.exitCode = 2;
  if (opt('--informe')) fs.writeFileSync(opt('--informe'), rows.join('\n') + '\n');
  if (opt('--json')) fs.writeFileSync(opt('--json'), JSON.stringify(out));
  if (!args.includes('--no-escribir') && !solo) embed(out);
}
