// Saca de Grillo.html el motor (el AudioWorklet), el análisis de muestras y los sonidos de fábrica, para usarlos en Node.
const fs = require('fs');

/** Texto del motor: lo que Grillo carga en el AudioWorklet, sin la envoltura del navegador. */
function engineSource(html) {
  const a = html.indexOf('const WORKLET_SRC = "'), line = html.slice(a, html.indexOf('\n', a)).replace(/<\/script>\s*$/, '');
  if (a < 0) throw new Error('No encuentro WORKLET_SRC en el HTML');
  const src = new Function(line + '\n; return WORKLET_SRC;')();
  return src.split('/* ══ GRILLO · envoltorio AudioWorklet ══ */')[0];
}

/** Fallos del original que Valley no copia. La comparación se hace contra el original con solo estos arreglos
    (make_reference.js mide también el original tal cual, para ver que no cambian nada más). */
const FIXES = [
  // El RETARDO a tempo va siempre a 120 hasta que se toca el tempo del proyecto
  ["if (!f || f.type !== fd.type) f = new CFx(fd.type, this.sr);", "if (!f || f.type !== fd.type) { f = new CFx(fd.type, this.sr); if (fd.type === 'delay') f.inst.bpm = this.P.bpm; }"],
  // Punch-in: la posición de escritura vuelve a 0 cada 10,9 s y las repeticiones pierden el sitio
  ["hl[this.w] = L[i]; hr[this.w] = R[i]; this.w = (this.w + 1) & M;", "hl[this.w & M] = L[i]; hr[this.w & M] = R[i]; this.w++;"],
  ["hl[w] = xl; hr[w] = xr;", "hl[w & M] = xl; hr[w & M] = xr;"],
  ["this.w = (w + 1) & M; this.tt++;", "this.w = w + 1; this.tt++;"],
  // GRANOS y CONGELAR: si el grano se acorta mientras suena, lee fuera de la ventana y sale un valor no numérico (SONIDO REINICIADO)
  ["const a = this.ga[k], w = HANN[(a * wk) | 0], b", "const a = this.ga[k], w = HANN[(a * wk) | 0] || 0, b"],
  ["w = HANN[(a * wk) | 0] * 0.55", "w = (HANN[(a * wk) | 0] || 0) * 0.55"],
  // Si el patrón mide un número exacto de bloques (a 48 kHz: 60, 75, 80, 90, 100, 120, 125, 150, 180 BPM…), ni la cadena ni el cambio de patrón avanzan
  ["if (switching && runEnd < this.t + BS) {", "if (switching && runEnd <= this.t + BS) {"],
  // Peines: al cambiar de tipo de filtro sigue por la posición del anterior, que puede caer fuera
  ["this.reset(); this.q0 = NaN; this.phv = NaN; }", "this.reset(); this.q0 = NaN; this.phv = NaN; this.bw = 0; this.rw = 0; }"],
];

function fixedSource(src) {
  for (const [a, b] of FIXES) { if (src.split(a).length !== 2) throw new Error('No encuentro en el original: ' + a); src = src.replace(a, () => b); }
  return src;
}

/** Análisis (AN) y fábrica (FACTORY): están en la parte de la interfaz, pero no tocan la página. */
function helperSource(html) {
  const a = html.indexOf('const AN = (() =>'), b = html.indexOf('/* ── base de datos local');
  if (a < 0 || b < 0) throw new Error('No encuentro AN / FACTORY en el HTML');
  return html.slice(a, b);
}

/** El Math de siempre con un azar repetible (el mismo que usa el motor de C++). */
function seededMath(seed) {
  const M = {};
  for (const k of Object.getOwnPropertyNames(Math)) M[k] = Math[k];
  let s = seed >>> 0;
  M.random = () => { s = (Math.imul(s, 1664525) + 1013904223) >>> 0; return s / 4294967296; };
  M.reseed = (x) => { s = x >>> 0; };
  return M;
}

/** Carga Grillo tal cual o, con fixed, con los arreglos de arriba. */
function load(htmlPath, fixed) {
  const html = fs.readFileSync(htmlPath, 'utf8'), M = seededMath(1234), engine = engineSource(html);
  const names = ['Engine', 'AN', 'FACTORY', 'newProject', 'newSound', 'newPattern', 'newTrack', 'newStep', 'newMod', 'newFx', 'newMaster', 'defP', 'SND_P', 'MST_P', 'MOD_T', 'FX_T',
    'FTYPES', 'FGROUPS', 'PUNCH', 'PUNCH_BANKS', 'PUNCH_DESC', 'XPM', 'FORMANTS', 'LFO_PRE', 'patLen', 'pNorm', 'pDen', 'filterResponse'];
  const G = new Function('Math', (fixed ? fixedSource(engine) : engine) + '\n' + helperSource(html) + '\nreturn { ' + names.join(', ') + ', resetFxSeed: () => { FX_SEED = 22222; } };')(M);
  G.Math = M;
  return G;
}

/** Los nombres que se ven, en inglés: están en la copia de las tablas que usa la interfaz (el AudioWorklet se
    queda como en el original, en español, porque el motor va por índices). Solo se cambian los textos. */
function useLabels(G, htmlPath) {
  const html = fs.readFileSync(htmlPath, 'utf8'), a = html.indexOf("<script>'use strict';"), b = html.indexOf('</script>', a);
  if (a < 0 || b < 0) throw new Error('No encuentro las tablas de la interfaz en el HTML');
  const L = new Function(html.slice(a + 8, b) + '\nreturn { SND_P, MST_P, MOD_T, FX_T, FTYPES, FGROUPS, PUNCH };')();
  const same = (x, y, what) => { if (x !== y) throw new Error('Las tablas de la interfaz y del motor no coinciden: ' + what); };
  const params = (to, from, what) => { same(to.length, from.length, what); to.forEach((p, i) => { same(p.id, from[i].id, what); same((p.opts || []).length, (from[i].opts || []).length, what + ' ' + p.id); p.label = from[i].label; p.opts = from[i].opts; }); };
  params(G.SND_P, L.SND_P, 'SND_P'); params(G.MST_P, L.MST_P, 'MST_P');
  for (const t of ['MOD_T', 'FX_T']) { same(Object.keys(G[t]).join(), Object.keys(L[t]).join(), t); for (const k in G[t]) { G[t][k].name = L[t][k].name; params(G[t][k].p, L[t][k].p, t + ' ' + k); } }
  same(G.FTYPES.length, L.FTYPES.length, 'FTYPES'); G.FTYPES.forEach((f, i) => { for (const k of ['n', 'c', 'r', 'v']) f[k] = L.FTYPES[i][k]; });
  same(G.PUNCH.length, L.PUNCH.length, 'PUNCH'); G.PUNCH.splice(0, G.PUNCH.length, ...L.PUNCH);
  same(G.FGROUPS.length, L.FGROUPS.length, 'FGROUPS'); G.FGROUPS.splice(0, G.FGROUPS.length, ...L.FGROUPS);
}

module.exports = { load, useLabels, engineSource, helperSource, seededMath, FIXES };
