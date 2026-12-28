// Runs the browser build in node: bakes a scene, plays it and compares the picture with the native simulator. Usage: node site/test/wasm.js [scene.json] [frame.ppm]
const fs = require('fs'), Cinema = require('../cinema.js');
(async () => {
  const text = fs.readFileSync(process.argv[2] || __dirname + '/../templates/torii.json', 'utf8'), log = [], M = await Cinema({print: s => log.push(s), printErr: s => log.push(s)});
  const ms = (name, f) => { const t = performance.now(), r = f(); console.log(name, (performance.now() - t).toFixed(0), 'ms', r); return r; };
  const s = M.stringToNewUTF8(text);
  ms('common', () => M._bake_common_pack());
  ms('draft', () => M._bake_scene_pack(s, 1));
  ms('final', () => M._bake_scene_pack(s, 0));
  ms('link', () => M._link_assets());
  const a = M.FS.readFile('/o/assets.bin'), P = await Cinema();
  P.HEAPU8.set(a, P._allocate(a.length));
  ms('start', () => P._start(4));
  let p; ms('10 frames', () => { for (let i = 0; i < 10; i++) p = P._frame(.07, 0, 0, 0); });
  console.log([...P.HEAPF64.subarray(P._work() / 8, P._work() / 8 + 8)].join(' '));
  ms('apply', () => P._apply(P.stringToNewUTF8(text)));
  ms('heights 128', () => P._heights(P.stringToNewUTF8(text), 128));
  if (process.argv[3]) { const o = Buffer.alloc(320 * 240 * 3); for (let i = 0; i < 76800; i++) for (let k = 0; k < 3; k++) o[i * 3 + k] = P.HEAPU8[p + i * 4 + k]; fs.writeFileSync(process.argv[3], Buffer.concat([Buffer.from('P6 320 240 255\n'), o])); }
  console.log(log.filter(l => l[0] == '@').join('\n'));
  if (!log.some(l => l.includes('"assets"')) || log.some(l => /"error"|ERROR/.test(l))) process.exit(1);
})();
