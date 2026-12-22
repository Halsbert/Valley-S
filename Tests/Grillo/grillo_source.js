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

module.exports = { load, engineSource, helperSource, seededMath, FIXES };
