// Genera las tablas de parámetros, filtros, moduladores y efectos de C++ a partir de Grillo.html,
// para no copiarlas a mano. Uso: node Tests/Grillo/make_tables.js Resources/Grillo/Grillo.html Source/Engine/Grillo
const fs = require('fs'), path = require('path');
const { load, useLabels } = require('./grillo_source.js');
const [,, htmlPath, outDir] = process.argv;
const G = load(htmlPath);
useLabels(G, htmlPath);

const num = (x) => { const s = String(x); return /[.e]/.test(s) ? s : s + '.0'; };
const str = (s) => '"' + String(s).replace(/\\/g, '\\\\').replace(/"/g, '\\"') + '"';
const CURVE = { lin: 'Curve::lin', exp: 'Curve::exp', int: 'Curve::integer', enum: 'Curve::options', bool: 'Curve::toggle' };

let cpp = '', n = 0;
const optNames = new Map();
function opts(o) {
  if (!o) return 'nullptr, 0';
  const key = o.join('|');
  if (!optNames.has(key)) {
    const name = 'opts' + n++;
    optNames.set(key, name);
    cpp += `    const char* const ${name}[] = { ${o.map(str).join(', ')} };\n`;
  }
  return `${optNames.get(key)}, ${o.length}`;
}
function list(name, ps) {
  const rows = ps.map((p) => `        { ${str(p.id)}, ${str(p.label)}, ${str(p.unit)}, ${num(p.min)}, ${num(p.max)}, ${num(p.def)}, ${CURVE[p.curve]}, ${num(p.lmin)}, ${num(p.lr)}, ${opts(p.opts)} }`);
  cpp += `    const Param ${name}[] =\n    {\n${rows.join(',\n')}\n    };\n\n`;
}

list('sndList', G.SND_P);
list('mstList', G.MST_P);
for (const k in G.MOD_T) list('mod_' + k, G.MOD_T[k].p);
for (const k in G.FX_T) list('fx_' + k, G.FX_T[k].p);

const MODE = { lp: 0, bp: 1, hp: 2, nt: 3, pk: 4, ab: 5, pz: 6 };
const EQM = { ls: 1, pk: 2, hs: 3 };
const ft = G.FTYPES.map((t) => {
  const k = t.k, mx = t.mx || [];
  return `        { ${str(t.n)}, ${str(t.c)}, ${str(t.r)}, ${str(t.v)}, ${t.g}, ${t.A}, ${t.mode}, { ${[0, 1, 2].map((i) => mx[i] ?? 0).join(', ')} }, ${mx.length}, ${t.o}, ${t.s}, ${t.lf}, ${t.post}, `
    + `${t.fat ? 'true' : 'false'}, ${k.op ? 1 : 0}, ${k.v ?? 0}, ${k.tap || 4}, ${k.ff ? 1 : 0}, ${k.dist || 0}, ${k.n || 0}, ${k.x || 0}, ${k.d || 0}, ${k.set || 0}, ${k.alt ? 1 : 0}, ${k.nt ? 1 : 0}, ${t.a === 'eq' ? EQM[k.m] : 0} }`;
});

const head = '// Generado por Tests/Grillo/make_tables.js a partir de Grillo.html. No editar a mano.\n';
let out = head + '#include "GrilloCore.h"\n\nnamespace valley::grillo\n{\nnamespace\n{\n' + cpp;
out += `    const char* const filterGroups[] = { ${G.FGROUPS.map(str).join(', ')} };\n}\n\n`;
out += `const ParamList soundParams { sndList, ${G.SND_P.length} };\nconst ParamList masterParams { mstList, ${G.MST_P.length} };\n\n`;
out += 'const ModType modTypes[numModTypes] =\n{\n' + Object.keys(G.MOD_T).map((k) => `    { ${str(k)}, ${str(G.MOD_T[k].name)}, ${G.MOD_T[k].voice ? 'true' : 'false'}, { mod_${k}, ${G.MOD_T[k].p.length} } }`).join(',\n') + '\n};\n\n';
out += 'const FxType fxTypes[numFxTypes] =\n{\n' + Object.keys(G.FX_T).map((k) => `    { ${str(k)}, ${str(G.FX_T[k].name)}, { fx_${k}, ${G.FX_T[k].p.length} } }`).join(',\n') + '\n};\n\n';
out += 'const FilterType filterTypes[numFilterTypes] =\n{\n' + ft.map((x) => x.slice(4)).join(',\n') + '\n};\n\n';
out += `const char* const punchNames[numPunch] =\n{\n    ${G.PUNCH.map(str).join(', ')}\n};\n\n`;
out += `const int punchBanks[2][16] = { { ${G.PUNCH_BANKS[0].join(', ')} }, { ${G.PUNCH_BANKS[1].join(', ')} } };\n\n`;
out += `const double expanderModes[15][5] =\n{\n    ${G.XPM.map((r) => '{ ' + r.join(', ') + ' }').join(', ')}\n};\n\n`;
out += `const double formants[3][5][3] =\n{\n${G.FORMANTS.map((s) => '    { ' + s.map((r) => '{ ' + r.join(', ') + ' }').join(', ') + ' }').join(',\n')}\n};\n\n`;
out += `const double defaultLfoPoints[${G.LFO_PRE[0][1].length}][3] = { ${G.LFO_PRE[0][1].map((r) => '{ ' + r.join(', ') + ' }').join(', ')} };\nconst int numDefaultLfoPoints = ${G.LFO_PRE[0][1].length};\n}\n`;
fs.writeFileSync(path.join(outDir, 'GrilloTables.cpp'), out);

const cap = (s) => s[0].toUpperCase() + s.slice(1);
let h = head + '#pragma once\n\nnamespace valley::grillo\n{\n';
h += `    /** Número de cada parámetro del sonido (el orden de SND_P). */\n    namespace si\n    {\n        enum : int { ${G.SND_P.map((p) => p.id).join(', ')}, count };\n    }\n\n`;
h += `    enum ModKind : int { ${Object.keys(G.MOD_T).map((k) => 'mod' + cap(k)).join(', ')}, numModTypes };\n`;
h += `    enum FxKind : int { ${Object.keys(G.FX_T).map((k) => 'fx' + cap(k)).join(', ')}, numFxTypes };\n\n`;
h += `    constexpr int numFilterTypes = ${G.FTYPES.length}, numPunch = ${G.PUNCH.length};\n}\n`;
fs.writeFileSync(path.join(outDir, 'GrilloIds.h'), h);
console.log('sonido', G.SND_P.length, '· moduladores', Object.keys(G.MOD_T).length, '· efectos', Object.keys(G.FX_T).length, '· filtros', G.FTYPES.length, '· punch-in', G.PUNCH.length);
