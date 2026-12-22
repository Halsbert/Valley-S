// Crea Resources/Grillo/GrilloDemo.json: el proyecto con el que arranca Grillo y las fichas de sus muestras de fábrica
// (el audio no hace falta: Valley lo sintetiza igual que el original, GrilloSamples.cpp).
//   node Tests/Grillo/make_demo.js Resources/Grillo/Grillo.html Resources/Grillo/GrilloDemo.json
const fs = require('fs'), { load } = require('./grillo_source.js');
const [, , htmlPath, outPath] = process.argv, { AN, FACTORY, FACTORY: { samples, demo } } = load(htmlPath);
const ids = {}, an = {}, metas = [];

for (const s of samples.call(FACTORY)) {
  const id = 'fabrica-' + s.key, a = AN.analyze(s.L, s.R || s.L, s.sr);
  ids[s.key] = id; an[s.key] = a;
  // La misma ficha que hace App.addSample
  metas.push({ id, name: String(s.name).toUpperCase().slice(0, 24), sr: s.sr, dur: s.L.length / s.sr, src: 'FÁBRICA', created: 0, bpm: a.bpm, key: a.key, slices: a.slices, feat: a.feat, root: a.root, cents: a.cents, mini: Array.from(AN.peaks(s.L, s.R || s.L, 64)) });
}

fs.writeFileSync(outPath, JSON.stringify({ project: demo.call(FACTORY, ids, an), samples: metas }) + '\n');
console.log('GrilloDemo.json:', fs.statSync(outPath).size, 'bytes,', metas.length, 'muestras');
