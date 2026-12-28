// Bakes scenes away from the page, and flies the finished one through its whole camera path to find the slowest moment.
importScripts('cinema.js');
let ready = null, log = [], cost;
const boot = async () => {
  const M = await Cinema({print: s => log.push(s), printErr: s => log.push(s)});
  M._bake_common_pack();
  cost = await (await fetch('cost_model.json')).json();
  return M;
};
onmessage = async e => {
  const {id, text, draft} = e.data, t0 = performance.now();
  try {
    const M = await (ready ||= boot());
    log = [];
    const p = M.stringToNewUTF8(text), ok = M._bake_scene_pack(p, draft ? 1 : 0) && M._link_assets();
    M._free(p);
    const lines = log.filter(l => l[0] === '@').map(l => JSON.parse(l.slice(1))), errors = log.filter(l => l.startsWith('ERROR')).map(l => ({type: 'error', text: l.slice(7)}));
    if (!ok) return postMessage({id, draft, ok: false, lines: lines.concat(errors)});
    const assets = M.FS.readFile('/o/assets.bin'), out = {id, draft, ok: true, lines, assets, pack: lines.find(l => l.type === 'pack')};
    if (!draft) {
      M.HEAPU8.set(assets, M._allocate(assets.length));
      M._start(0);
      let slow = 0, at = 0, sum = 0, over = '';
      const n = 36, lo = new Uint8Array(76800).fill(255), hi = new Uint8Array(76800);
      for (let i = 0; i < n; i++) {
        M._seek(3 + i * 4.1);
        M._frame(.07, 0, 0, 0);
        const px = M._frame(.07, 0, 0, 0), w = M.HEAPF64.subarray(M._work() / 8, M._work() / 8 + 8);
        let ms = cost.base_ms;
        for (let k = 0; k < cost.ns.length; k++) ms += w[k] * cost.ns[k] / 1e6;
        if (ms > slow) slow = ms, at = 3 + i * 4.1;
        sum += ms, over ||= M.UTF8ToString(M._overflow());
        for (let k = 0; k < 76800; k += 7) { const v = M.HEAPU8[px + k * 4 + 1]; if (v < lo[k]) lo[k] = v; if (v > hi[k]) hi[k] = v; }
      }
      let still = 0, c = 0;
      for (let k = 0; k < 76800; k += 7) c++, still += hi[k] - lo[k] < 10;
      out.check = {fps: 1000 / (sum / n), lowest: 1000 / slow, at, over, still: still / c};
    }
    out.ms = performance.now() - t0;
    postMessage(out, [assets.buffer]);
  } catch (err) { postMessage({id, draft, ok: false, lines: [{type: 'error', text: String(err)}]}); ready = null; }
};
