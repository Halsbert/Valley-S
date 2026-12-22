// Presets de fábrica de Percuspín: se generan con el propio motor de la página (estilo × arquetipo × modificador),
// se equilibran con B.finish y se guardan empaquetados dentro de la página, en <script id="presets">:
//   { sounds: [sonido…], kits: [kit…], cajas: { estilo: caja de Suricaja } }
// Cada estilo da 50 sonidos (10 arquetipos × la base y sus 4 modificadores) y 5 kits (la base y cada modificador,
// con los 8 arquetipos de su disposición). La caja de acompañamiento del BUCLE se copia de los presets de Suricaja.
// Uso: node Tests/Percu/build_presets.js Resources/Percu/Percuspin.html [--solo <estilo>] [--informe <archivo.tsv>] [--no-escribir] [--hilos N] [--json <archivo>]
//   --hilos N   reparte los estilos en N procesos (un estilo por proceso) y junta el resultado en el orden de siempre
//   --json      guarda los sonidos empaquetados en un archivo aparte (lo usan los procesos de --hilos)
// Cada arquetipo usa una semilla fija (sale de su nombre), así que repetirlo da los mismos presets si no cambia el motor.
const fs = require('fs'), vm = require('vm'), path = require('path'), os = require('os'), cp = require('child_process');
const args = process.argv.slice(2), file = args[0], opt = (k) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : null; };
let html = fs.readFileSync(file, 'utf8');
const ds = html.indexOf('<script id="dsp">'), de = html.indexOf('</script>', ds);
const ctx = { console, Float32Array, Float64Array, Int32Array, Uint8Array, Uint32Array, Int16Array, Map, Set, Math, JSON, Date, ArrayBuffer, DataView };
vm.createContext(ctx); vm.runInContext(html.slice(html.indexOf('>', ds) + 1, de), ctx);
const B = ctx.B;
const HEAD = ['estilo', 'familia', 'sonido', 'capas', 'efectos', 'ms', 'pico', 'rms', 'cresta', 'graves', 'medios', 'agudos', 'largo_s', 'flojo_db', 'var_db', 'recortes', 'limites'].join('\t');
const solo = opt('--solo'), hilos = Math.max(1, parseInt(opt('--hilos') || '1', 10) || 1);

/* la caja de acompañamiento de cada estilo: el primer preset de Suricaja de ese estilo sin modificador */
const cajas = () => {
  const f = path.join(path.dirname(file), '..', 'Caja', 'Suricaja.html'), h = fs.readFileSync(f, 'utf8'), a = h.indexOf('<script id="presets" type="application/json">'), b = h.indexOf('</script>', a);
  const list = JSON.parse(h.slice(a + 45, b)), out = {};
  for (const sid of B.STYLE_IDS) { const p = list.find((x) => x.s === sid && !x.m) || list.find((x) => x.s === sid); if (p) out[sid] = p; }
  return out;
};
/* los 5 kits de cada estilo: la disposición del estilo con la base o con cada modificador. Los pads apuntan a la lista de sonidos */
const kits = (sounds) => {
  const out = [], idx = {}; sounds.forEach((p, i) => { idx[p.s + '|' + p.a + '|' + (p.m || '')] = i; });
  for (const sid of B.STYLE_IDS) {
    const st = B.STYLES[sid];
    [null].concat(st.mods).forEach((mod) => {
      const seen = {}, d = st.kit.map((ai, p) => {
        const ar = st.arch[ai], fam = ar[1], i = idx[sid + '|' + ar[0] + '|' + (mod || '')], nth = seen[fam] || 0; seen[fam] = nth + 1;
        if (i === undefined) throw new Error('falta el sonido ' + sid + ' ' + ar[0] + ' ' + mod);
        return { i, t: 36 + p, g: B.FAMGRP[fam] || 0, v: B.FAMVOL[fam], p: Math.round((B.FAMPAN[fam] || 0) * (nth % 2 ? -1 : 1) * 100) / 100, a: 0, r: B.patFor(sid, fam, nth) };
      });
      out.push({ n: 'KIT ' + (mod || 'BASE'), s: sid, b: st.bpm, d });
    });
  }
  return out;
};
/* escribe los presets dentro de la página */
const embed = (sounds) => {
  const out = { sounds, kits: kits(sounds), cajas: cajas() }, pi = html.indexOf('<script id="presets" type="application/json">'), pe = html.indexOf('</script>', pi);
  html = html.slice(0, pi) + '<script id="presets" type="application/json">' + JSON.stringify(out) + html.slice(pe);
  fs.writeFileSync(file, html); console.log('escrito en', file, '·', sounds.length, 'sonidos ·', out.kits.length, 'kits ·', Object.keys(out.cajas).length, 'cajas');
};
/* resumen por familia: cuántos sonidos quedan fuera de sus límites de graves y agudos */
const resumen = (rows) => {
  const fam = {}; for (const r of rows.slice(1)) { const c = r.split('\t'), f = c[1]; fam[f] = fam[f] || [0, 0, 0]; fam[f][0]++; if (c[16] !== 'OK') fam[f][1]++; fam[f][2] = Math.max(fam[f][2], +c[5]); }
  for (const f of B.FAMS) if (fam[f]) console.log('  ' + f.padEnd(10), String(fam[f][0]).padStart(4), 'sonidos ·', fam[f][1], 'fuera de límites · el más lento', fam[f][2], 'ms');
};

if (hilos > 1 && !solo) {
  /* en paralelo: un proceso por estilo, como mucho «hilos» a la vez */
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'percuspin-')), t0 = Date.now(), ids = B.STYLE_IDS.slice(), done = {};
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
    console.log('sonidos', out.length, 'en', ((Date.now() - t0) / 1000).toFixed(1), 's con', hilos, 'procesos'); resumen(rows);
    if (opt('--informe')) fs.writeFileSync(opt('--informe'), rows.join('\n') + '\n');
    if (!args.includes('--no-escribir')) embed(out);
    fs.rmSync(tmp, { recursive: true, force: true });
  };
  start();
} else {
  const render = (K, o) => B.renderKick(K, Object.assign({ sr: 48000 }, o || {}));
  const out = [], rows = [HEAD];
  let worst = null, nan = 0, clip = 0; const t0 = Date.now();
  const bad = (x) => { for (let i = 0; i < x.length; i++) if (!isFinite(x[i])) return true; return false; };
  for (const sid of B.STYLE_IDS) {
    if (solo && sid !== solo) continue;
    const st = B.STYLES[sid];
    st.arch.forEach((ar, ai) => {
      const seed = (B.hash(sid + '|' + ar[0]) % 999999937) + 1;
      for (const mod of [null].concat(st.mods)) {
        const t = Date.now(), K = B.generate(sid, seed, mod ? { arch: ai, mod } : { arch: ai }), r = B.finish(K, render), ms = Date.now() - t;
        const a = B.analyze(r.outL, r.outR, r.sr), lim = B.FAMLIM[K.fam], lo = a.sub + a.lowmid;
        /* un golpe flojo (velocidad 40) y una variante: que no salga nada raro */
        const soft = render(K, { lvl: B.velLevel(40 / 127, K.toque.curva), ref: r.ref }), v2 = render(K, { vari: 2, ref: r.ref });
        if (bad(r.outL) || bad(r.outR) || bad(soft.outL) || bad(soft.outR) || bad(v2.outL) || bad(v2.outR)) { nan++; console.log('NaN en', sid, K.name); }
        if (r.clips) clip++;
        const pk = (x) => B.g2db(Math.max(B.peak(x.outL), B.peak(x.outR))), fuera = [lo > lim[0] ? 'GRAVES' : '', a.high < lim[1] ? 'POCOS AGUDOS' : '', a.high > lim[2] ? 'MUCHOS AGUDOS' : ''].filter(Boolean).join('+') || 'OK';
        rows.push([st.name, K.fam, K.name, K.parts.map((p) => B.ENG[p.type].short).join(' '), K.fx.map((f) => f.type).join(' '), ms, a.peakDb.toFixed(1), a.rmsDb.toFixed(1), a.crest.toFixed(1),
          lo.toFixed(3), a.mid.toFixed(3), a.high.toFixed(3), (r.n / r.sr).toFixed(2), (pk(soft) - pk(r)).toFixed(1), (pk(v2) - pk(r)).toFixed(1), r.clips, fuera].join('\t'));
        if (!worst || ms > worst[1]) worst = [sid + ' ' + K.name, ms];
        out.push(B.pack(K));
      }
    });
    if (!solo) process.stdout.write(st.name + ' ');
  }
  console.log((solo ? '' : '\n') + 'sonidos', out.length, 'en', ((Date.now() - t0) / 1000).toFixed(1), 's · el más lento', worst && worst[0], worst && worst[1] + ' ms', '· NaN', nan, '· con recortes', clip);
  if (!solo) resumen(rows);
  if (nan) process.exitCode = 2;
  if (opt('--informe')) fs.writeFileSync(opt('--informe'), rows.join('\n') + '\n');
  if (opt('--json')) fs.writeFileSync(opt('--json'), JSON.stringify(out));
  if (!args.includes('--no-escribir') && !solo) embed(out);
}
