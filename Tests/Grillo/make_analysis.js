// Analiza unos audios con el código original de Grillo (AN.analyze) para compararlo con el de C++ (GrilloAnalysis.cpp).
// Uso: node make_analysis.js <Grillo.html> <carpeta de salida>
const fs = require('fs'), path = require('path');
const { load } = require('./grillo_source.js');
const [,, htmlPath, outDir] = process.argv, { AN, FACTORY } = load(htmlPath, true);
fs.mkdirSync(outDir, { recursive: true });

let s = 99; const rnd = () => { s = (Math.imul(s, 1664525) + 1013904223) >>> 0; return s / 2147483648 - 1; };
const make = (sr, sec, f) => { const x = new Float32Array(Math.round(sr * sec)); for (let i = 0; i < x.length; i++) x[i] = f(i / sr); return x; };
const list = [], add = (id, sr, L, R) => list.push({ id, sr, L, R: R || null });

for (const f of FACTORY.samples()) add('fabrica_' + f.key, f.sr, f.L, f.R === f.L ? null : f.R);

// Ritmos a varios tempos y frecuencias, con bombo, caja y platos
for (const [bpm, sr, bars] of [[90, 44100, 1], [128, 48000, 2], [140, 48000, 1], [174, 44100, 2], [101.5, 96000, 1]]) {
  const beat = 60 / bpm, hit = (t, at, d) => (t < at ? 0 : Math.exp(-(t - at) / d));
  const f = (t) => { let v = 0; for (let k = 0; k < bars * 4; k++) { const a = k * beat, u = t - a;
    if (u >= 0 && k % 2 === 0) v += 0.8 * Math.sin(2 * Math.PI * (50 * u + 4 * (1 - Math.exp(-u / 0.03)))) * hit(t, a, 0.12);
    if (u >= 0 && k % 2 === 1) v += 0.5 * rnd() * hit(t, a, 0.06);
    if (u >= beat / 2) v += 0.2 * rnd() * hit(t, a + beat / 2, 0.02); } return v; };
  add('ritmo_' + bpm, sr, make(sr, beat * 4 * bars, f), bpm === 128 ? make(sr, beat * 4 * bars, f) : null);
}
// Acordes (tonalidad), notas sueltas, ruido, silencio y audios muy cortos
const chord = (hz) => (t) => hz.reduce((a, h) => a + 0.12 * (Math.sin(2 * Math.PI * h * t) + 0.4 * Math.sin(4 * Math.PI * h * t)), 0);
add('acorde_do', 48000, make(48000, 2.5, chord([261.63, 329.63, 392, 523.25])));
add('acorde_lam', 44100, make(44100, 3, chord([220, 261.63, 329.63, 440])));
for (const hz of [41.2, 110, 451, 1318]) add('nota_' + hz, 48000, make(48000, 0.9, (t) => 0.6 * Math.sin(2 * Math.PI * hz * t) * Math.exp(-t / 0.5)));
add('ruido', 48000, make(48000, 1.2, () => rnd() * 0.3));
add('silencio', 48000, make(48000, 1, () => 0));
add('minimo', 48000, make(48000, 0.0005, () => rnd()));
add('corto', 22050, make(22050, 0.05, (t) => rnd() * Math.exp(-t / 0.01)));

fs.writeFileSync(path.join(outDir, 'analysis.json'), JSON.stringify(list.map((x) => {
  fs.writeFileSync(path.join(outDir, x.id + '.smp'), Buffer.concat((x.R ? [x.L, x.R] : [x.L]).map((c) => Buffer.from(c.buffer, c.byteOffset, c.byteLength))));
  const a = AN.analyze(x.L, x.R || x.L, x.sr);
  return { id: x.id, sr: x.sr, n: x.L.length, stereo: !!x.R, bpm: a.bpm, key: a.key, slices: a.slices, feat: a.feat, root: a.root, cents: a.cents, mini: Array.from(AN.peaks(x.L, x.R || x.L, 64)) };
})));
console.log('audios', list.length);
