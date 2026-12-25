// Renderiza los presets con el motor original de BOMBO (JavaScript) para compararlo con el de C++.
// Uso: node make_reference.js <Bombo.html> <carpeta de salida> [primero] [cuántos] [paso]
//      node make_reference.js <Bombo.html> <carpeta de salida> muestra     (solo capas con audio propio)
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
// Casos: cada preset a 48 kHz; uno de cada 9 también a 44,1 kHz, transpuesto y con cola completa
const cases = [];
for (let i = first; i < Math.min(presets.length, first + count); i += step) {
  const K = B.unpack(presets[i]);
  cases.push({ name: i + '', K, sr: 48000, tr: 0 });
  if (i % 9 === 0) {
    cases.push({ name: i + '_44k', K, sr: 44100, tr: 0 });
    cases.push({ name: i + '_tr5', K, sr: 48000, tr: 5 });
    const K2 = JSON.parse(JSON.stringify(K)); K2.len = 0; cases.push({ name: i + '_cola', K: K2, sr: 48000, tr: 0 });
    const K3 = JSON.parse(JSON.stringify(K)); K3.bpm = 137; cases.push({ name: i + '_137', K: K3, sr: 48000, tr: -3 });
  }
}
const mine = own ? require('./sample_cases.js')(B, presets, outDir, [{ sr: 48000, tr: 0 }, { sr: 44100, tr: 0 }, { sr: 48000, tr: 7 }, { sr: 96000, tr: -5 }, { sr: 48000, tr: -12 }]) : { samples: {}, cases: [] };
cases.push(...mine.cases);
const list = [];
for (const c of cases) {
  B._pc.clear(); for (const k of Object.keys(B._ir)) delete B._ir[k];
  const r = B.renderKick(c.K, { sr: c.sr, tr: c.tr, samples: mine.samples });
  const buf = Buffer.alloc(r.n * 8);
  for (let i = 0; i < r.n; i++) { buf.writeFloatLE(r.outL[i], i * 4); buf.writeFloatLE(r.outR[i], r.n * 4 + i * 4); }
  fs.writeFileSync(path.join(outDir, c.name + '.f32'), buf);
  list.push({ name: c.name, sr: c.sr, tr: c.tr, n: r.n, K: c.K });
}
fs.writeFileSync(path.join(outDir, 'cases.json'), JSON.stringify(list));
console.log('casos', list.length);
