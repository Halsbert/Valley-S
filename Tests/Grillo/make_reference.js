// Toca una colección de proyectos con el motor original de Grillo (JavaScript) para compararlos con el de C++.
// Uso: node make_reference.js <Grillo.html> <carpeta de salida> [proyecto.grillo | -] [paso]   (se reparte solo entre varios procesos)
//   [paso]: con 3, solo uno de cada tres casos y sin pasar el original sin arreglar (más rápido, para la CI)
const fs = require('fs'), path = require('path'), { fork } = require('child_process');
const { load } = require('./grillo_source.js');

const [,, htmlPath, outDir, privateProject, stepArg, partArg] = process.argv, STEP = Math.max(1, +stepArg || 1), CPUS = require('os').cpus().length;
const PARTS = CPUS > 8 ? Math.min(12, CPUS - 4) : CPUS, BS = 128;

if (!partArg) {
  fs.mkdirSync(outDir, { recursive: true });
  let left = PARTS, failed = false;
  for (let p = 0; p < PARTS; p++) fork(__filename, [htmlPath, outDir, privateProject || '-', String(STEP), String(p)]).on('exit', (code) => {
    failed = failed || code !== 0;
    if (--left) return;
    const all = []; for (let q = 0; q < PARTS; q++) all.push(...JSON.parse(fs.readFileSync(path.join(outDir, 'part' + q + '.json'), 'utf8')));
    fs.writeFileSync(path.join(outDir, 'cases.json'), JSON.stringify(all));
    const changed = all.filter((c) => c.fixed);
    if (STEP > 1) { console.log(failed ? 'ha fallado alguna parte' : all.length + ' casos (uno de cada ' + STEP + ')'); process.exit(failed ? 1 : 0); }
    console.log(failed ? 'ha fallado alguna parte' : all.length + ' casos. El original sin arreglar da lo mismo, bit a bit, en ' + (all.length - changed.length) + '; cambian:');
    for (const c of changed) console.log('  ' + c.name.padEnd(24) + (c.rawErrors.length ? 'el original: ' + c.rawErrors.join(' ') : ''));
    process.exit(failed ? 1 : 0);
  });
} else main(+partArg);

function main(part) {
  const G = load(htmlPath, true), RAW = load(htmlPath, false), { Engine, AN, FACTORY, FTYPES, FX_T, MOD_T, SND_P, MST_P, PUNCH, pDen } = G;
  const f32 = (a) => Buffer.from(a.buffer, a.byteOffset, a.byteLength);

  // ── muestras: las de fábrica y las del proyecto privado, si se da ──
  const smp = {}, ids = {}, an = {};
  const addSample = (id, L, R, sr) => {
    const a = AN.analyze(L, R === L ? null : R, sr, { fast: true });
    smp[id] = { id, L, R, sr, wt: a.wt, part: a.part }; return a;
  };
  for (const s of FACTORY.samples()) { ids[s.key] = s.key; const a = addSample(s.key, s.L, s.R, s.sr); an[s.key] = Object.assign(a, { slices: AN.slicesFrom(AN.mono(s.L, s.R), s.sr, 16, 0.5) }); }
  let mine = null;
  if (privateProject && privateProject !== '-') {
    const b = fs.readFileSync(privateProject), jl = b.readUInt32LE(8), head = JSON.parse(b.toString('utf8', 12, 12 + jl)), base = 12 + jl;
    for (const s of head.samples) {
      const ch = []; for (let c = 0; c < s.ch; c++) { const x = new Float32Array(s.n); for (let i = 0; i < s.n; i++) x[i] = b.readInt16LE(base + s.off + (c * s.n + i) * 2) / 32768; ch.push(x); }
      addSample(s.id, ch[0], ch[1] || ch[0], s.sr);
    }
    mine = head.project;
  }
  if (part === 0) {
    const list = [];
    for (const id in smp) {
      const s = smp[id], stereo = s.R !== s.L; list.push({ id, sr: s.sr, n: s.L.length, stereo, frames: s.wt.n });
      fs.writeFileSync(path.join(outDir, 'sample_' + id + '.f32'), Buffer.concat([f32(s.L)].concat(stereo ? [f32(s.R)] : [], [f32(s.wt.data), f32(s.part)])));
    }
    fs.writeFileSync(path.join(outDir, 'samples.json'), JSON.stringify(list));
  }

  // ── ayudas para montar proyectos ──
  let seed = 1; const rnd = () => { seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0; return seed / 4294967296; };
  const pick = (a) => a[Math.floor(rnd() * a.length)], range = (a, b) => a + rnd() * (b - a), clone = (x) => JSON.parse(JSON.stringify(x));
  const project = (bpm) => { const P = G.newProject(); P.bpm = bpm || 120; return P; };
  const sound = (P, i, key, p, mode) => {
    const s = P.sounds[i]; s.mode = mode || 'mel'; Object.assign(s.p, p || {});
    if (key) { s.zones = [{ sid: key, root: mode === 'chop' ? 60 : an[key].root, cents: mode === 'chop' ? 0 : an[key].cents, lo: 0, hi: 127, vlo: 0, vhi: 127 }]; s.slices = mode === 'chop' ? an[key].slices.slice() : [0]; }
    return s;
  };
  const mod = (s, type, p, routes, extra) => { const m = G.newMod(type, s.nid++); Object.assign(m.p, p); m.routes = routes || []; Object.assign(m, extra || {}); s.mods.push(m); return m; };
  const fx = (s, type, p) => { const f = G.newFx(type, s.nid++); Object.assign(f.p, p); s.fx.push(f); return f; };
  const step = (P, pi, i, k, n, v, ex) => { const st = G.newStep(Array.isArray(n) ? n[0] : n, v); if (Array.isArray(n)) st.n = n; P.patterns[pi].tracks[i].steps[k] = Object.assign(st, ex || {}); };
  const notes = (P, i, list, ex) => list.forEach((n, j) => n != null && step(P, 0, i, j * 2 % 16, n, 0.6 + 0.1 * (j % 5), Object.assign({ l: 1.6 }, ex)));
  const randomParams = (list, amount, skip) => { const o = {}; for (const p of list) if (rnd() < amount && !(skip && skip.includes(p.id))) o[p.id] = pDen(p, rnd()); return o; };

  // ── casos ──
  const cases = []; let index = 0, chosen = 0;
  const add = (name, build, seconds, o) => { const mineTurn = (index++ % STEP === 0 || name === 'demo') && chosen++ % PARTS === part; seed = 7919 * index; if (!mineTurn) return; const r = build() || {}; cases.push(Object.assign({ name, seconds, sr: 48000, messages: [] }, o, r)); };
  const play = (P, more) => ({ P, messages: [[0, { t: 'play' }]].concat(more || []) });
  const block = (s, sr) => Math.round((s * (sr || 48000)) / BS);

  const MEL = [48, 60, 55, 67, 72, 51, 63, 79];
  // motores de síntesis
  const ENG = {
    sampler: [0, [{}, { loop: 1, start: 0.1, len: 0.05, tune: -7, fine: 30 }, { rev: 1, start: 0.3 }, { rev: 1, loop: 1, start: 0.2, len: 0.02 }]],
    stretch: [1, [{}, { st_speed: 0.3, st_size: 40, loop: 1 }, { rev: 1, st_speed: 2.5, st_size: 200 }, { tune: 12, st_speed: 0 }]],
    granular: [2, [{ gr_pos: 0.4, gr_dens: 40, gr_spray: 0.3, gr_pitch: 5 }, { gr_scan: 1.5, rev: 1, gr_size: 20, gr_dens: 90 }, { gr_size: 400, gr_dens: 60 }]],
    wavetable: [3, [{ wt_pos: 0.3 }, { wt_pos: 0.9, wt_bend: 0.7 }, { wt_bend: -0.8, tune: 24 }]],
    fm: [4, [{}, { fm_ratio: 3.5, fm_index: 6, fm_fb: 0.7 }, { fm_pos: 0.6, fm_ratio: 0.5, fm_index: 2 }]],
    aditiva: [5, [{ ad_pos: 0.3 }, { ad_parts: 7.4, ad_tilt: -0.6, ad_odd: 0.8 }, { ad_str: 0.3, ad_odd: -0.7, ad_tilt: 0.4 }]],
    fisica: [6, [{ ph_decay: 0.8 }, { ph_damp: 0.9, ph_exc: 0.3, ph_dry: 0.5 }]],
    vocoder: [7, [{ loop: 1 }, { vc_car: 1, vc_form: 5, vc_q: 0.9, loop: 1 }, { vc_car: 2, vc_speed: 0.4, vc_dry: 0.4 }]],
  };
  for (const name in ENG) ENG[name][1].forEach((p, j) => ['coro', 'vocales', null].forEach((key, q) => add('motor-' + name + '-' + j + '-' + (key || 'nada'), () => {
    const P = project(140); sound(P, 0, key, Object.assign({ engine: ENG[name][0], ar: 0.3, vol: -6 }, p)); notes(P, 0, MEL.slice(q)); return play(P);
  }, 1.7, { sr: q === 1 ? 44100 : 48000 })));
  add('oscilador', () => { const P = project(150); sound(P, 0, null, { engine: 3, osc_lvl: 1, osc_wave: 0.35 }); sound(P, 1, 'bajo', { osc_lvl: 0.8, osc_wave: 1, osc_oct: 1, osc_det: 12 }); mod(P.sounds[0], 'lfo', { shape: 1, rate: 0.7 }, [{ to: 'osc_wave', d: 0.6 }, { to: 'osc_det', d: 0.3 }]); notes(P, 0, MEL); notes(P, 1, MEL); return play(P); }, 2.5);

  // los 96 filtros, en la voz (con corte, resonancia y variación en marcha) y como efecto
  FTYPES.forEach((t, k) => {
    add('filtro-' + k, () => {
      const P = project(140), s = sound(P, 0, k % 2 ? 'coro' : null, { engine: 3, osc_lvl: 0.7, osc_wave: 0.5, flt_type: k, cut: 700, res: 0.55, fvar: 0.35, fenv: 0.3, drive: k % 3 ? 0 : 0.5, fpan: k % 4 ? 0 : 0.4, vol: -10 });
      mod(s, 'lfo', { shape: 0, rate: 1.7 }, [{ to: 'cut', d: 0.35 }, { to: 'res', d: 0.3 }, { to: 'fvar', d: 0.4 }]); notes(P, 0, MEL); return play(P);
    }, 1.4);
    add('filtro-fx-' + k, () => {
      const P = project(140), s = sound(P, 0, 'break', { vol: -8 }, 'chop'), f = fx(s, 'filter', { type: k, cut: 1200, res: 0.6, var: 0.5, drive: k % 2 ? 0.3 : 0, pan: k % 3 ? 0 : -0.5 });
      mod(s, 'lfo', { shape: 1, rate: 0.9 }, [{ to: 'f' + f.id + '.cut', d: 0.4 }]); for (let j = 0; j < 16; j += 2) step(P, 0, 0, j, j / 2, 0.9); return play(P);
    }, 1.2);
  });

  // los 22 efectos: de fábrica y con los mandos al azar
  for (const type in FX_T) for (let j = 0; j < 4; j++) add('efecto-' + type + '-' + j, () => {
    const P = project([120, 97, 174, 140][j]), s = sound(P, 0, 'break', { vol: -7 }, 'chop'), c = sound(P, 1, 'campana', { vol: -9 });
    for (const x of [s, c]) fx(x, type, j ? randomParams(FX_T[type].p, 0.8) : {});
    if (type === 'freeze') for (const x of [s, c]) { x.fx[0].p.on = 0; x.p.vol = -4; P.patterns[0].tracks[P.sounds.indexOf(x)].lanes = { ['f' + x.fx[0].id + '.on']: { len: 16, pts: [[0, 0, 2], [5, 1, 2], [12, 0, 2]] } }; }
    for (let k = 0; k < 16; k += 2) step(P, 0, 0, k, k / 2, 0.8); step(P, 0, 1, 0, 72, 0.7); step(P, 0, 1, 7, 79, 0.7); return play(P);
  }, 2.4);

  // los 32 punch-in sobre la demostración: entran, salen y vuelven a entrar
  const demo = () => FACTORY.demo(ids, an);
  PUNCH.forEach((n, k) => add('punch-' + (k + 1), () => play(demo(), [[block(0.9), { t: 'punch', id: k + 1 }], [block(2.1), { t: 'punch', id: 0 }], [block(2.6), { t: 'punch', id: k + 1 }], [block(2.75), { t: 'punch', id: 0 }]]), 3.4));
  add('punch-carril', () => { const P = demo(); [3, 3, 0, 8, 8, 0, 12, 16, 0, 0, 20, 20, 24, 27, 0, 28].forEach((v, k) => { P.patterns[0].master.fx[k] = v; }); return play(P); }, 6);

  // moduladores
  for (let shape = 0; shape < 9; shape++) for (const trig of [0, 1, 2]) add('lfo-' + shape + '-' + trig, () => {
    const P = project(130), s = sound(P, 0, 'coro', { engine: 3, cut: 2000, vol: -9 }), f = fx(s, 'delay', {});
    const m = mod(s, 'lfo', { shape, trig, rate: 5, sync: shape % 2 ? 7 : 0, phase: 0.2, uni: shape % 2, delay: trig ? 0.1 : 0, rise: 0.2, smooth: shape === 4 ? 0.3 : 0 }, [{ to: 'cut', d: 0.4 }, { to: 'tune', d: 0.05 }, { to: 'f' + f.id + '.mix', d: 0.3 }], { shp: G.LFO_PRE[(shape + trig * 4) % 12][1] });
    mod(s, 'macro', { val: 0.7 }, [{ to: 'm' + m.id + '.rate', d: 0.3 }]); notes(P, 0, MEL); return play(P);
  }, 1.8);
  add('moduladores', () => {
    const P = project(128), s = sound(P, 0, 'coro', { engine: 2, vol: -9 }), c = sound(P, 1, 'break', {}, 'chop'), f = fx(s, 'filter', { type: 40 });
    mod(s, 'env', { a: 0.05, d: 0.2, s: 0.3, r: 0.4 }, [{ to: 'gr_pos', d: 0.5 }, { to: 'f' + f.id + '.cut', d: 0.4 }]); mod(s, 'rand', {}, [{ to: 'pan', d: 0.8 }]); mod(s, 'rand', { uni: 1 }, [{ to: 'gr_size', d: 0.5 }]);
    mod(s, 'vel', {}, [{ to: 'cut', d: -0.4 }]); mod(s, 'key', {}, [{ to: 'pan', d: 0.4 }]); mod(s, 'follow', { src: 4 }, [{ to: 'vol', d: -0.3 }]); mod(s, 'follow', { src: 2 }, [{ to: 'f' + f.id + '.res', d: 0.5 }]);
    mod(c, 'step', { rate: 0, glide: 0.2 }, [{ to: 'tune', d: 0.2 }]); mod(c, 'step', { rate: 3, n: 7 }, [{ to: 'cut', d: 0.3 }]); mod(c, 'key', {}, [{ to: 'pan', d: 1 }]);
    mod(c, 'script', { a: 0.4, b: 0.9 }, [{ to: 'pan', d: 0.5 }], { expr: 'b % 1 < A ? sin(t * 9) * B : (s & 1 ? -v : rnd() - 0.5)' }); mod(P.master, 'lfo', { rate: 0.8 }, [{ to: 'vol', d: 0.1 }]);
    notes(P, 0, MEL); for (let k = 0; k < 16; k += 1) step(P, 0, 1, k, k % 7, 0.4 + (k % 4) * 0.2); return play(P);
  }, 5);
  ['sin(b * PI) * A', 'max(-1, min(1, tanh(t * 4) - pow(ph, 2) * B))', '(n - 60) / 24', 'floor(b * 4) % 2 ? 1 : -1', 'abs(cos(t)) > 0.5 && v > .2 || 0', '-(1 - 2 * ph) ** 2', '', 'n >', 's / 16'].forEach((expr, k) => add('script-' + k, () => {
    const P = project(125), s = sound(P, 0, 'coro', { engine: 3, vol: -9 }); mod(s, 'script', { a: 0.6, b: 0.4 }, [{ to: 'cut', d: -0.6 }, { to: 'tune', d: 0.1 }], { expr }); notes(P, 0, MEL); return play(P);
  }, 1.6));

  // secuenciador
  add('secuencia-pasos', () => {
    const P = project(133); P.swing = 0.6; const keys = ['bombo', 'caja', 'hat', 'hato', 'palmas'];
    keys.forEach((k, i) => { sound(P, i, k, { vol: -6 }, 'chop'); const t = P.patterns[0].tracks[i]; t.speed = [3, 1, 5, 0, 4][i]; t.len = [16, 12, 7, 5, 24][i]; for (let q = 0; q < t.len; q++) if (rnd() < 0.7) step(P, 0, i, q, 0, range(0.2, 1), { p: pick([1, 1, 0.5]), r: pick([1, 1, 2, 3, 8]), u: range(-0.5, 0.5), c: pick([0, 0, 1, 2, 4, 7, 10, 11]), l: range(0.1, 4) }); });
    return play(P);
  }, 9);
  add('secuencia-cadena', () => { const P = demo(); P.chainMode = true; P.chain = [0, 1, 1, 0, 1]; P.patterns[1].tracks[8].len = 12; return play(P, [[block(9), { t: 'global', g: { bpm: 104, swing: 0.3, metro: false, chain: [1, 0], chainMode: true, cur: 0 } }]]); }, 13);
  add('secuencia-120', () => {  // a 48 kHz, el compás mide 750 bloques exactos
    const P = demo(), g = (o) => ({ t: 'global', g: Object.assign({ bpm: 120, swing: 0, metro: false, chain: [0, 1], chainMode: true, cur: 0 }, o) }); P.bpm = 120; P.swing = 0; P.chain = [0, 1]; P.chainMode = true;
    return play(P, [[block(4.5), g({ chainMode: false, cur: 0 })], [block(6.5), g({ chainMode: false, cur: 1 })]]);
  }, 9);
  add('secuencia-cambios', () => { const P = demo(), g = (o) => ({ t: 'global', g: Object.assign({ bpm: 104, swing: 0.12, metro: false, chain: [0], chainMode: false, cur: 0 }, o) }); const s2 = clone(P.sounds[8]); s2.p.tune = 5; s2.fx.push(G.newFx('chorus', s2.nid++)); const p2 = clone(P.patterns[1]); p2.tracks[9].steps[2] = G.newStep(0, 0.9);
    return play(P, [[block(1), g({ cur: 1 })], [block(3.3), { t: 'sound', i: 8, s: s2 }], [block(3.9), { t: 'pattern', i: 1, p: p2 }], [block(4.5), g({ cur: 1, bpm: 131 })], [block(6), { t: 'stop' }], [block(6.4), { t: 'play' }], [block(7), Object.assign({ t: 'master' }, { s: Object.assign(clone(P.master), { p: { vol: -9 } }) })]]); }, 8);
  add('secuencia-carriles', () => {
    const P = project(118), s = sound(P, 0, 'coro', { engine: 3, vol: -8 }), f = fx(s, 'delay', {}), m = mod(s, 'lfo', { rate: 3 }, [{ to: 'pan', d: 0.6 }]);
    notes(P, 0, MEL, {}); P.patterns[0].tracks[0].lanes = { cut: { len: 24, pts: [[0, 0.3, 0.5], [6, 0.9, -0.5], [13, 0.4, 2], [18, 0.8, 0]] }, ['f' + f.id + '.mix']: { len: 7, pts: [[1, 0.1, 0], [5, 0.7, 0]] }, ['m' + m.id + '.rate']: { len: 16, pts: [[3, 0.5, 0]] }, wt_pos: { len: 16, pts: [] } };
    P.patterns[0].master.lanes = { vol: { len: 16, pts: [[0, 0.7, 0], [8, 0.9, 0.2]] } };
    step(P, 0, 0, 5, 70, 0.8, { k: { cut: 0.9, ['f' + f.id + '.fb']: 0.8, ['m' + m.id + '.amt']: 0.2, engine: 4 / 7, arp_on: 1, poly: 0 } }); return play(P);
  }, 5);
  for (let mode = 0; mode < 5; mode++) add('arpegio-' + mode, () => { const P = project(126); sound(P, 0, 'campana', { arp_on: 1, arp_mode: mode, arp_chord: mode + 2, arp_rate: mode, arp_oct: 1 + mode % 3, arp_gate: 0.4, vol: -8 }); sound(P, 1, 'break', { arp_on: 1, arp_mode: mode }, 'chop'); step(P, 0, 0, 0, 60, 0.8, { l: 6 }); step(P, 0, 0, 8, [55, 62, 71], 0.8, { l: 5, k: { cut: 0.5 } }); step(P, 0, 1, 4, [1, 3, 5], 0.8, { l: 4 });
    return play(P, [[block(1.5), { t: 'on', i: 0, n: 72, v: 0.9 }], [block(1.9), { t: 'on', i: 0, n: 76, v: 0.9 }], [block(2.4), { t: 'off', i: 0, n: 72 }], [block(2.8), { t: 'off', i: 0, n: 76 }]]); }, 3.4);
  add('en-directo', () => { const P = demo(), M = []; for (let k = 0; k < 40; k++) { const i = pick([0, 1, 3, 5, 7, 8]), n = i === 8 ? k % 9 : 40 + Math.floor(rnd() * 40), b = Math.floor(rnd() * 1200); M.push([b, { t: 'on', i, n, v: range(0.2, 1) }], [b + 20 + Math.floor(rnd() * 300), { t: 'off', i, n }]); } M.sort((a, b) => a[0] - b[0]); return { P, messages: M }; }, 4.5);
  add('muchas-voces', () => { const P = project(120); for (let i = 0; i < 12; i++) sound(P, i, 'coro', { engine: 3, wt_pos: i / 12, ar: 3, vol: -20 }); const M = []; for (let k = 0; k < 110; k++) M.push([k * 4, { t: 'on', i: k % 12, n: 40 + (k * 7) % 40, v: 0.7 }]); return { P, messages: M }; }, 1.6);

  // proyectos al azar: cada uno mezcla de todo
  const VOICE_SKIP = ['arp_on', 'vol', 'poly'];
  for (let q = 0; q < 70; q++) add('azar-' + q, () => {
    const P = project(range(70, 190)); P.swing = rnd() < 0.5 ? rnd() : 0; const keys = Object.keys(ids), nTracks = 2 + Math.floor(rnd() * 4);
    for (let i = 0; i < nTracks; i++) {
      const chop = rnd() < 0.35, s = sound(P, i, rnd() < 0.9 ? pick(keys) : null, Object.assign(randomParams(SND_P, 0.35, VOICE_SKIP), { vol: range(-18, -8), poly: rnd() < 0.7 ? 1 : 0, arp_on: rnd() < 0.15 ? 1 : 0, res: range(0, 0.8) }), chop ? 'chop' : 'mel');
      for (let j = Math.floor(rnd() * 3); j > 0; j--) fx(s, pick(Object.keys(FX_T)), randomParams(FX_T[Object.keys(FX_T)[0]].p, 0));
      for (const f of s.fx) Object.assign(f.p, randomParams(FX_T[f.type].p, 0.6));
      const targets = SND_P.filter((p) => p.curve !== 'enum' && p.curve !== 'bool' && !p.id.startsWith('arp')).map((p) => p.id).concat(...s.fx.map((f) => FX_T[f.type].p.map((p) => 'f' + f.id + '.' + p.id)));
      for (let j = Math.floor(rnd() * 4); j > 0; j--) { const type = pick(Object.keys(MOD_T).filter((t) => t !== 'script')); mod(s, type, randomParams(MOD_T[type].p, 0.6), [0, 1, 2].slice(0, 1 + Math.floor(rnd() * 3)).map(() => ({ to: pick(targets), d: range(-0.5, 0.5) }))); }
      const t = P.patterns[0].tracks[i]; t.speed = pick([1, 2, 3, 3, 3, 4, 5]); t.len = pick([16, 16, 12, 7, 32]);
      for (let k = 0; k < t.len; k++) if (rnd() < 0.35) step(P, 0, i, k, chop ? Math.floor(rnd() * 12) : 36 + Math.floor(rnd() * 48), range(0.3, 1), { l: range(0.2, 6), r: pick([1, 1, 1, 2, 4]), p: pick([1, 1, 0.6]), u: rnd() < 0.3 ? range(-0.4, 0.4) : 0, k: rnd() < 0.2 ? { [pick(targets)]: rnd() } : {} });
      if (rnd() < 0.4) t.lanes = { [pick(targets)]: { len: pick([8, 16, 32]), pts: [0, 3, 7].map((x) => [x, rnd(), range(-0.8, 0.8)]) } };
    }
    if (rnd() < 0.5) fx(P.master, pick(Object.keys(FX_T)), {}); return play(P);
  }, 3, { sr: q % 5 === 4 ? 44100 : q % 7 === 6 ? 96000 : 48000 });

  add('demo', () => play(demo()), 20);
  if (mine) { add('privado', () => play(mine), 24); add('privado-cadena', () => play(Object.assign(clone(mine), { chainMode: true })), 24); }

  // ── a tocar ──
  const list = [];
  const run = (G, c) => {
    const E = new G.Engine(c.sr), blocks = Math.round((c.seconds * c.sr) / BS), out = [new Float32Array(BS), new Float32Array(BS)], all = Buffer.alloc(blocks * BS * 8), errors = [];
    for (const id in smp) E.msg(Object.assign({ t: 'sample' }, smp[id]));
    G.Math.reseed(1234); G.resetFxSeed();
    E.msg({ t: 'init', p: clone(c.P) });
    let q = 0; const t0 = process.hrtime.bigint();
    for (let b = 0; b < blocks; b++) {
      while (q < c.messages.length && c.messages[q][0] <= b) E.msg(clone(c.messages[q++][1]));
      E.process(null, null, out[0], out[1]);
      f32(out[0]).copy(all, b * BS * 8); f32(out[1]).copy(all, b * BS * 8 + BS * 4);
      for (const o of E.outbox) if (o.t === 'err') errors.push(o.msg); E.outbox.length = 0;
    }
    return { all, blocks, errors, ms: Number(process.hrtime.bigint() - t0) / 1e6 };
  };
  for (const c of cases) {
    const r = run(G, c), raw = STEP > 1 ? r : run(RAW, c);
    fs.writeFileSync(path.join(outDir, c.name + '.f32'), r.all);
    list.push({ name: c.name, sr: c.sr, blocks: r.blocks, project: c.P, messages: c.messages, ms: r.ms, errors: r.errors, fixed: !raw.all.equals(r.all), rawErrors: raw.errors });
  }
  fs.writeFileSync(path.join(outDir, 'part' + part + '.json'), JSON.stringify(list));
}
