// Renderiza los sonidos con el motor original de PERCUSPÍN (JavaScript) para compararlo con el de C++.
// Uso: node make_reference.js <Percuspin.html> <carpeta de salida> [primero] [cuántos] [paso]
//      node make_reference.js <Percuspin.html> <carpeta de salida> capas       (cada modelo de las capas nuevas, con mandos al azar)
//      node make_reference.js <Percuspin.html> <carpeta de salida> muestra     (solo capas con audio propio)
// Cada sonido se toca de una manera distinta (nivel, variante, frecuencia, transposición), así se prueba el TOQUE entero.
const fs = require('fs'), path = require('path'), vm = require('vm');
const [,, htmlPath, outDir, firstArg, countArg, stepArg] = process.argv;
const html = fs.readFileSync(htmlPath, 'utf8');
const script = (id) => { const s = html.indexOf('id="' + id + '"'); return html.slice(html.indexOf('>', s) + 1, html.indexOf('</script>', s)); };
const ctx = { console, Float32Array, Float64Array, Int32Array, Uint8Array, Uint32Array, Int16Array, Map, Math, JSON, Date, ArrayBuffer, DataView };
vm.createContext(ctx); vm.runInContext(script('dsp'), ctx);
const B = ctx.B, sounds = JSON.parse(script('presets')).sounds;
fs.mkdirSync(outDir, { recursive: true });
// Maneras de tocar cada sonido: nivel (1 = el más fuerte), variante, frecuencia y transposición (AFINAR del pad)
const WAYS = [
  { lvl: 1, vari: 0, sr: 48000, tr: 0 }, { lvl: 0.4, vari: 0, sr: 48000, tr: 0 }, { lvl: 1, vari: 2, sr: 48000, tr: 0 },
  { lvl: 0.6, vari: 3, sr: 44100, tr: 0 }, { lvl: 0.2, vari: 1, sr: 48000, tr: 4 }, { lvl: 0.8, vari: 1, sr: 96000, tr: -3 },
];
/** Cada modelo de las capas de Percuspín (y la MANO), varias veces y con todos sus mandos al azar. */
function layers() {
  const out = [], r = B.rng(2026), models = [['metal', 'modelo', 4], ['sacudida', 'tipo', 5], ['campana', 'modelo', 4], ['madera', 'modelo', 3], ['baqueta', 'tipo', 7]];
  for (const [type, id, count] of models) for (let m = 0; m < count; m++) for (let t = 0; t < 12; t++) {
    const pt = B.newPart(type);
    for (const d of B.ENG[type].defs) pt.p[d.id] = d.o ? r.int(0, d.o.length - 1) : d.i ? r.int(d.min, d.max) : t < 2 ? (t ? d.max : d.min) : d.e ? r.exp(Math.max(d.min, 1e-3), d.max) : r.range(d.min, d.max);
    pt.p[id] = m; pt.seed = r.int(1, 9999); pt.pit = r.int(-12, 12); if (t % 4 === 3) pt.str = r.range(0.5, 2);
    const K = B.newSound(); K.name = type + ' ' + m; K.key = r.int(40, 84); K.cola = 1.5; K.fx = []; K.parts = [pt];
    out.push(Object.assign({ name: type + '_' + m + '_' + t, K }, WAYS[out.length % WAYS.length]));
  }
  return out;
}
let cases = [], samples = {};
if (firstArg === 'muestra') ({ samples, cases } = require('../Kick/sample_cases.js')(B, sounds, outDir, WAYS));
else if (firstArg === 'capas') cases = layers();
else {
  const first = +(firstArg || 0), end = Math.min(sounds.length, first + +(countArg || sounds.length)), step = Math.max(1, +(stepArg || 1));
  for (let i = first; i < end; i += step) cases.push(Object.assign({ name: i + '', K: B.unpack(sounds[i]) }, WAYS[(i / step | 0) % WAYS.length]));
}
const list = [];
for (const c of cases) {
  B._pc.clear(); B._pcB = 0; for (const k of Object.keys(B._ir)) delete B._ir[k];
  const base = { sr: c.sr, tr: c.tr, samples };
  let r = B.renderKick(c.K, base);
  if (c.lvl < 1 || c.vari) r = B.renderKick(c.K, Object.assign({ lvl: c.lvl, vari: c.vari, ref: r.ref }, base));
  const buf = Buffer.alloc(r.n * 8);
  for (let i = 0; i < r.n; i++) { buf.writeFloatLE(r.outL[i], i * 4); buf.writeFloatLE(r.outR[i], r.n * 4 + i * 4); }
  fs.writeFileSync(path.join(outDir, c.name + '.f32'), buf);
  list.push({ name: c.name, sr: c.sr, tr: c.tr, lvl: c.lvl, vari: c.vari, n: r.n, K: c.K });
}
fs.writeFileSync(path.join(outDir, 'cases.json'), JSON.stringify(list));
console.log('casos', list.length);
