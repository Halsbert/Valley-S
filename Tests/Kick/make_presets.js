// Presets de fábrica de Bombo, ya desempaquetados (con todos sus valores), para Kickopotamus. Sirve igual para Suricaja.
// Uso: node Tests/Kick/make_presets.js Resources/Kick/Bombo.html Resources/Kick/KickPresets.json.gz
//      node Tests/Kick/make_presets.js Resources/Caja/Suricaja.html Resources/Caja/CajaPresets.json.gz
//      node Tests/Kick/make_presets.js Resources/Percu/Percuspin.html Resources/Percu/PercuPresets.json.gz   (los kits enteros)
// Hay que volver a ejecutarlo si cambia la página. Cada preset va como texto JSON (el mismo que guarda Bombo),
// para que Valley S. lo guarde y se lo pase a la ventana de Bombo sin tocar ni un decimal.
const fs = require('fs'), vm = require('vm'), zlib = require('zlib');
const [,, htmlPath, outPath] = process.argv;
const html = fs.readFileSync(htmlPath, 'utf8');
const ds = html.indexOf('<script id="dsp">'), de = html.indexOf('</script>', ds);
const ctx = { console, Float32Array, Float64Array, Int32Array, Uint8Array, Uint32Array, Int16Array, Map, Math, JSON, Date, ArrayBuffer, DataView };
vm.createContext(ctx); vm.runInContext(html.slice(html.indexOf('>', ds) + 1, de), ctx);
const B = ctx.B;
const pi = html.indexOf('id="presets"');
const packed = JSON.parse(html.slice(html.indexOf('>', pi) + 1, html.indexOf('</script>', pi)));
const out = {
  version: 1,
  styles: B.STYLE_IDS.map((id) => ({ id, name: B.STYLES[id].name })),
  presets: packed.kits ? packed.kits.map((p) => JSON.stringify(B.unpackKit(p, packed.sounds))) : packed.map((p) => JSON.stringify(B.unpack(p))),
};
fs.writeFileSync(outPath, zlib.gzipSync(Buffer.from(JSON.stringify(out), 'utf8'), { level: 9 }));
console.log('estilos', out.styles.length, 'presets', out.presets.length, '→', outPath);
