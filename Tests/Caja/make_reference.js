// Renderiza los presets con el motor original de SURICAJA (JavaScript) para compararlo con el de C++.
// Uso: node make_reference.js <Suricaja.html> <carpeta de salida> [primero] [cuántos] [paso]
//      node make_reference.js <Suricaja.html> <carpeta de salida> muestra     (solo capas con audio propio)
// Cada preset se toca de una manera distinta (nivel, variante, frecuencia, transposición), así se prueba el TOQUE entero.
const fs = require('fs'), path = require('path'), vm = require('vm');
const [,, htmlPath, outDir, firstArg, countArg, stepArg] = process.argv;
const html = fs.readFileSync(htmlPath, 'utf8');
const ds = html.indexOf('<script id="dsp">'), de = html.indexOf('</script>', ds);
const src = html.slice(html.indexOf('>', ds) + 1, de);
const ctx = { console, Float32Array, Float64Array, Int32Array, Uint8Array, Uint32Array, Int16Array, Map, Math, JSON, Date, ArrayBuffer, DataView };
vm.createContext(ctx); vm.runInContext(src, ctx);
const B = ctx.B;
const pi = html.indexOf('id="presets"');
const presets = JSON.parse(html.slice(html.indexOf('>', pi) + 1, html.indexOf('</script>', pi)));
fs.mkdirSync(outDir, { recursive: true });
const own = firstArg === 'muestra', first = own ? presets.length : +(firstArg || 0), count = +(countArg || presets.length), step = Math.max(1, +(stepArg || 1));
// Maneras de tocar cada preset: nivel (1 = el más fuerte), variante, frecuencia y transposición
const WAYS = [
  { lvl: 1, vari: 0, sr: 48000, tr: 0 }, { lvl: 0.45, vari: 0, sr: 48000, tr: 0 }, { lvl: 1, vari: 2, sr: 48000, tr: 0 },
  { lvl: 0.7, vari: 3, sr: 44100, tr: 0 }, { lvl: 0.2, vari: 1, sr: 48000, tr: 4 }, { lvl: 0.85, vari: 1, sr: 96000, tr: -2 },
];
const cases = [];
for (let i = first; i < Math.min(presets.length, first + count); i += step) {
  const K = B.unpack(presets[i]), w = WAYS[i % WAYS.length];
  cases.push(Object.assign({ name: i + '', K }, w));
  if (i % 10 === 0) { /* el mismo en bucle de un tiempo, a 140 */ const K2 = JSON.parse(JSON.stringify(K)); K2.len = 1; K2.bpm = 140; cases.push({ name: i + '_bucle', K: K2, lvl: 0.6, vari: 2, sr: 48000, tr: 0 }); }
}
const mine = own ? require('../Kick/sample_cases.js')(B, presets, outDir, WAYS) : { samples: {}, cases: [] };
cases.push(...mine.cases);
const list = [];
for (const c of cases) {
  B._pc.clear(); for (const k of Object.keys(B._ir)) delete B._ir[k];
  const base = { sr: c.sr, tr: c.tr, samples: mine.samples };
  let r = B.renderKick(c.K, base);
  if (c.lvl < 1 || c.vari) r = B.renderKick(c.K, Object.assign({ lvl: c.lvl, vari: c.vari, ref: r.ref }, base));
  const buf = Buffer.alloc(r.n * 8);
  for (let i = 0; i < r.n; i++) { buf.writeFloatLE(r.outL[i], i * 4); buf.writeFloatLE(r.outR[i], r.n * 4 + i * 4); }
  fs.writeFileSync(path.join(outDir, c.name + '.f32'), buf);
  list.push({ name: c.name, sr: c.sr, tr: c.tr, lvl: c.lvl, vari: c.vari, n: r.n, K: c.K });
}
fs.writeFileSync(path.join(outDir, 'cases.json'), JSON.stringify(list));
console.log('casos', list.length);
