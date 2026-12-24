// Capas MUESTRA (audio propio) para comparar Kickopotamus y Suricaja con sus páginas: unos audios inventados, siempre los
// mismos, y bombos o cajas que los tocan con todos los mandos de la capa.
const fs = require('fs'), path = require('path');

function audios() {
  let s = 7; const rnd = () => { s = (Math.imul(s, 1664525) + 1013904223) >>> 0; return s / 2147483648 - 1; };
  const make = (sr, sec, f) => { const x = new Float32Array(Math.round(sr * sec)); for (let i = 0; i < x.length; i++) x[i] = f(i / sr); return x; };
  const tone = (hz, dec, amp) => (t) => amp * (Math.sin(2 * Math.PI * hz * t) * Math.exp(-t / dec) + rnd() * 0.4 * Math.exp(-t / 0.002));
  const mono = (sr, L) => ({ sr, L, R: L }), out = {};
  out.sgrave = mono(44100, make(44100, 0.6, tone(55, 0.2, 0.8)));
  out.vestereo = { sr: 48000, L: make(48000, 0.45, tone(190, 0.09, 0.5)), R: make(48000, 0.45, tone(97, 0.12, 0.3)) };
  out.vlargo = { sr: 96000, L: make(96000, 2.5, (t) => 0.2 * Math.sin(2 * Math.PI * 110 * t) + 0.1 * rnd()), R: make(96000, 2.5, (t) => 0.2 * Math.sin(2 * Math.PI * 82.4 * t)) };
  out.vcorto = mono(22050, make(22050, 0.012, () => rnd() * 0.9));
  out.vfuerte = mono(48000, make(48000, 0.3, tone(70, 0.1, 2.5)));
  return out;
}

/** Los audios como los carga la página (con su tono y su pico) y los casos. ways: maneras de tocar cada caso. */
module.exports = function (B, presets, outDir, ways) {
  const samples = audios(), info = [], cases = [];
  for (const id in samples) {
    const x = samples[id], n = x.L.length, m = new Float32Array(n);
    for (let i = 0; i < n; i++) m[i] = (x.L[i] + x.R[i]) * 0.5;
    x.f0 = B.detectF0(m, x.sr); x.peak = Math.max(B.peak(x.L), B.peak(x.R));
    const two = x.R !== x.L;
    fs.writeFileSync(path.join(outDir, id + '.smp'), Buffer.concat((two ? [x.L, x.R] : [x.L]).map((c) => Buffer.from(c.buffer))));
    info.push({ id, sr: x.sr, n, stereo: two, f0: x.f0, peak: x.peak });
  }
  fs.writeFileSync(path.join(outDir, 'samples.json'), JSON.stringify(info));

  const layers = [
    {}, { p: { rev: 1 } }, { p: { ini: 0.35, gan: 6 } }, { p: { afinar: 1 }, pit: 5 }, { p: { norm: 0, gan: -4 }, pol: -1 }, { pit: -7, str: 1.6 }, { off: 12, fi: 8, end: 0.6, fo: 40 },
    { c: { eF: 1800, eG: 7, dM: 1, dD: 0.5, dX: 0.8, hp: 90, lp: 6000 } }, { kt: false, pit: 12, p: { afinar: 1, rev: 1, ini: 0.1 } }, { str: 0.5, p: { afinar: 1, ini: 0.2, gan: 3 } },
  ];
  let k = 0;
  for (const id in samples) for (let j = 0; j < layers.length; j++, k++) {
    /* unas veces sola y otras encima de un preset con sus efectos */
    const K = JSON.parse(JSON.stringify(B.unpack(presets[(k * 37) % presets.length])));
    const part = B.newPart('muestra', Object.assign({ smp: { id, name: id.toUpperCase() }, vol: -3 }, layers[j]));
    if (k % 3 === 0) K.parts = [part]; else K.parts.push(part);
    if (k % 4 === 0) K.len = 0;
    cases.push(Object.assign({ name: 'm_' + id + '_' + j, K }, ways[k % ways.length]));
  }
  return { samples, cases };
};
