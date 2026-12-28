// The map: x to the right, z (straight ahead at direction 0) upwards.
import {$, L} from './ui.js';
import {S, changed, here, refresh, select} from './app.js';
const TAU = Math.PI * 2, r1 = v => Math.round(v * 2) / 2;
let c, g, zoom = 1, ox = 128, oz = 128, k = 1, w = 0, h = 0, base = null, line = [], drag = null, live = false;
const X = x => w / 2 + (x - ox) * k, Z = z => h / 2 - (z - oz) * k, ux = p => (p - w / 2) / k + ox, uz = p => (h / 2 - p) / k + oz;
const radius = o => [o.rx ?? o.r ?? 20, o.rz ?? o.r ?? 20];

function handles() { // of the selected thing: [name, x, z, round]
  const s = S.sel, d = S.doc;
  if (!s) return [];
  if (s.kind === 'feature' || (s.kind === 'plant' && d.plants[s.i]?.area)) {
    const o = s.kind === 'feature' ? d.terrain.features[s.i] : d.plants[s.i].area;
    if (o.kind === 'river') return [['end', o.x2 ?? 200, o.z2 ?? 128]];
    const [a, b] = radius(o);
    return [['rx', o.x + a, o.z], ['rz', o.x, o.z - b]];
  }
  if (s.kind === 'item' && d.items[s.i]?.model) { const o = d.items[s.i], y = (o.yaw ?? 0) * TAU / 360, l = 26 / k; return [['yaw', o.x + Math.sin(y) * l, o.z + Math.cos(y) * l, 1]]; }
  if (s.kind === 'effect' && 'x' in d.effects[s.i]) { const o = d.effects[s.i]; return [['w', o.x + (o.w ?? 40) / 2, o.z], ['d', o.x, o.z - (o.d ?? 30) / 2]]; }
  if (s.kind === 'key') { const p = d.camera.points[s.i], y = (p[3] ?? 0) * TAU / 360, l = 34 / k; return [['yaw', p[0] + Math.sin(y) * l, p[2] + Math.cos(y) * l, 1]]; }
  if (s.kind === 'camera') {
    const q = d.camera;
    if (q.kind === 'glide') { const y = (q.yaw ?? 0) * TAU / 360, l = 34 / k; return [['yaw', q.at[0] + Math.sin(y) * l, q.at[2] + Math.cos(y) * l, 1]]; }
    return [['radius', (q.at?.[0] ?? 128) + (q.radius ?? 44), q.at?.[1] ?? 128]];
  }
  return [];
}
function hit(px, pz) {
  for (const q of handles()) if (Math.hypot(X(q[1]) - px, Z(q[2]) - pz) < 11) return {handle: q[0]};
  const d = S.doc, near = (x, z, r = 11) => Math.hypot(X(x) - px, Z(z) - pz) < r;
  if (d.camera.kind === 'path') for (let i = 0; i < d.camera.points.length; i++) if (near(d.camera.points[i][0], d.camera.points[i][2], 9)) return {kind: 'key', i};
  for (let i = d.items.length - 1; i >= 0; i--) if (near(d.items[i].x ?? 128, d.items[i].z ?? 128)) return {kind: 'item', i};
  for (let i = d.effects.length - 1; i >= 0; i--) if ('x' in d.effects[i] && near(d.effects[i].x, d.effects[i].z, 9)) return {kind: 'effect', i};
  const cam = d.camera.at;
  if (d.camera.kind !== 'path' && cam && near(cam[0], d.camera.kind === 'glide' ? cam[2] : cam[1], 12)) return {kind: 'camera', i: 0};
  for (let i = d.terrain.features.length - 1; i >= 0; i--) { const f = d.terrain.features[i]; if (near(f.x, f.z, 12)) return {kind: 'feature', i}; }
  let best = null, size = 1e9; // else the smallest outline around the pointer
  d.terrain.features.forEach((f, i) => { const [a, b] = radius(f), x = (ux(px) - f.x) / a, z = (uz(pz) - f.z) / b; if (f.kind !== 'river' && f.kind !== 'mountains' && x * x + z * z < 1 && a * b < size) size = a * b, best = {kind: 'feature', i}; });
  return best;
}
const object = s => ({feature: () => S.doc.terrain.features[s.i], item: () => S.doc.items[s.i], effect: () => S.doc.effects[s.i], plant: () => S.doc.plants[s.i].area, key: () => S.doc.camera.points[s.i], camera: () => S.doc.camera})[s.kind]();
const angle = (x, z) => Math.round(Math.atan2(x, z) * 360 / TAU);

export const map = {
  init() {
    c = $('map'), g = c.getContext('2d');
    new ResizeObserver(() => map.draw()).observe(c);
    c.onwheel = e => { e.preventDefault(); const b = c.getBoundingClientRect(), px = e.clientX - b.left, pz = e.clientY - b.top, x = ux(px), z = uz(pz); zoom = Math.min(8, Math.max(1, zoom * Math.exp(-e.deltaY * .0015))), size(), ox += x - ux(px), oz += z - uz(pz), map.draw(); };
    c.onpointerdown = e => {
      const b = c.getBoundingClientRect(), px = e.clientX - b.left, pz = e.clientY - b.top, q = hit(px, pz);
      c.setPointerCapture(e.pointerId);
      if (q?.handle) return void (drag = {handle: q.handle, o: object(S.sel)});
      if (!q) { drag = {pan: [px, pz, ox, oz], moved: 0}; return; }
      select(q);
      const o = object(q), at = q.kind === 'key' ? [o[0], o[2]] : q.kind === 'camera' ? [o.at[0], o.kind === 'glide' ? o.at[2] : o.at[1]] : [o.x ?? 128, o.z ?? 128];
      drag = {o, q, dx: at[0] - ux(px), dz: at[1] - uz(pz)};
      if (o.kind === 'river') drag.x2 = (o.x2 ?? 200) - at[0], drag.z2 = (o.z2 ?? 128) - at[1];
    };
    c.onpointermove = e => {
      const b = c.getBoundingClientRect(), px = e.clientX - b.left, pz = e.clientY - b.top;
      if (!drag) { const q = hit(px, pz); c.style.cursor = q?.handle ? 'crosshair' : q ? 'move' : 'grab'; return; }
      const x = ux(px), z = uz(pz), o = drag.o, s = S.sel, kind = s?.kind === 'effect' || s?.kind === 'key' || s?.kind === 'camera' ? 'live' : 'bake', at = s?.kind === 'key' ? [o?.[0], o?.[2]] : s?.kind === 'camera' ? [o?.at?.[0], o?.kind === 'glide' ? o?.at?.[2] : o?.at?.[1]] : [o?.x, o?.z];
      if (drag.pan) { ox = drag.pan[2] - (px - drag.pan[0]) / k, oz = drag.pan[3] + (pz - drag.pan[1]) / k, drag.moved += 1, map.draw(); return; }
      if (drag.handle) {
        const dx = x - at[0], dz = z - at[1], m = {rx: () => (o.rx = Math.max(2, r1(Math.abs(dx)))), rz: () => (o.rz = Math.max(2, r1(Math.abs(dz)))), end: () => (o.x2 = r1(x), o.z2 = r1(z)), w: () => (o.w = Math.max(2, r1(Math.abs(dx) * 2))), d: () => (o.d = Math.max(2, r1(Math.abs(dz) * 2))), radius: () => (o.radius = Math.max(5, r1(Math.hypot(dx, dz)))), yaw: () => (s.kind === 'key' ? (o[3] = angle(dx, dz)) : (o.yaw = angle(dx, dz)))};
        m[drag.handle]();
      } else {
        const nx = Math.min(255, Math.max(0, r1(x + drag.dx))), nz = Math.min(255, Math.max(0, r1(z + drag.dz)));
        if (s.kind === 'key') o[0] = nx, o[2] = nz;
        else if (s.kind === 'camera') o.at[0] = nx, o.at[o.kind === 'glide' ? 2 : 1] = nz;
        else o.x = nx, o.z = nz;
        if ('x2' in drag) o.x2 = nx + drag.x2, o.z2 = nz + drag.z2;
      }
      live = s.kind === 'feature', changed(kind, false, 'drag'), map.draw();
    };
    c.onpointerup = c.onpointercancel = () => { if (drag?.pan && drag.moved < 3) select(null); else if (drag && !drag.pan) refresh(); drag = null; };
  },
  centre: () => [r1(ox), r1(oz)],
  path() { line = []; if (S.live) for (let t = 0; t < 240; t += 2) { const q = here(t); line.push([q[0], q[2]]); } },
  ground() { live = false, base = Object.assign(document.createElement('canvas'), {width: 256, height: 256}), base.getContext('2d').putImageData(S.ground, 0, 0); },
  draw() {
    if (!g || !S.doc || S.page !== 'scene') return;
    size();
    g.fillStyle = '#0e1013', g.fillRect(0, 0, w, h);
    g.save(), g.translate(X(0), Z(0)), g.scale(k, -k), g.imageSmoothingEnabled = zoom < 3;
    if (live && S.heights) g.drawImage(relief(), 0, 0, 256, 256); else if (base) g.drawImage(base, 0, 0, 256, 256);
    g.restore();
    g.fillStyle = '#0c1d1299';
    for (const t of S.trees) g.fillRect(X(t[0]) - 1.2, Z(t[1]) - 1.2, 2.4, 2.4);
    const d = S.doc, sel = (kind, i) => S.sel?.kind === kind && S.sel.i === i, ring = (o, on, label) => { const [a, b] = radius(o); g.setLineDash(on ? [] : [5, 4]), g.lineWidth = on ? 2 : 1, g.strokeStyle = on ? '#ff9a6c' : '#ffffff70', g.beginPath(), g.ellipse(X(o.x ?? 128), Z(o.z ?? 128), a * k, b * k, 0, 0, TAU), g.stroke(), g.setLineDash([]); if (label) tag(X(o.x), Z(o.z), label, on); };
    const icon = {hill: '⛰', island: '◒', lake: '≈', flat: '▭', mountains: '▲', river: '∿'};
    d.terrain.features.forEach((f, i) => { const on = sel('feature', i); if (f.kind === 'river') { g.lineWidth = Math.max(2, (f.r ?? 4) * k), g.strokeStyle = on ? '#ff9a6c80' : '#ffffff30', g.beginPath(), g.moveTo(X(f.x), Z(f.z)), g.lineTo(X(f.x2 ?? 200), Z(f.z2 ?? 128)), g.stroke(), tag(X(f.x), Z(f.z), icon.river, on); } else ring(f, on, icon[f.kind]); });
    if (S.sel?.kind === 'plant' && d.plants[S.sel.i]?.area) ring(d.plants[S.sel.i].area, true);
    d.effects.forEach((e, i) => { if (!('x' in e)) return; const on = sel('effect', i); g.strokeStyle = on ? '#ff9a6c' : '#ffd97a80', g.lineWidth = on ? 2 : 1, g.strokeRect(X(e.x - (e.w ?? 40) / 2), Z(e.z + (e.d ?? 30) / 2), (e.w ?? 40) * k, (e.d ?? 30) * k), tag(X(e.x), Z(e.z), '✦', on); });
    if (line.length) { // camera
      g.strokeStyle = '#7fd0ffb0', g.lineWidth = 1.5, g.beginPath(), line.forEach((p, i) => (i ? g.lineTo(X(p[0]), Z(p[1])) : g.moveTo(X(p[0]), Z(p[1])))), g.stroke();
      const q = here(), l = 30, a = q[3];
      g.fillStyle = '#7fd0ff38', g.beginPath(), g.moveTo(X(q[0]), Z(q[2])), g.lineTo(X(q[0]) + Math.sin(a - .54) * l * 2, Z(q[2]) - Math.cos(a - .54) * l * 2), g.lineTo(X(q[0]) + Math.sin(a + .54) * l * 2, Z(q[2]) - Math.cos(a + .54) * l * 2), g.fill();
      g.fillStyle = '#7fd0ff', g.beginPath(), g.arc(X(q[0]), Z(q[2]), 4, 0, TAU), g.fill();
      const at = d.camera.at;
      if (d.camera.kind === 'path') d.camera.points.forEach((p, i) => tag(X(p[0]), Z(p[2]), i + 1, sel('key', i)));
      else if (at) tag(X(at[0]), Z(d.camera.kind === 'glide' ? at[2] : at[1]), '◎', S.sel?.kind === 'camera');
    }
    d.items.forEach((o, i) => { const on = sel('item', i), x = X(o.x ?? 128), z = Z(o.z ?? 128), y = (o.yaw ?? 0) * TAU / 360; g.fillStyle = on ? '#ff7a45' : o.tree ? '#8fd07a' : '#ffd9a0', g.strokeStyle = '#000a', g.lineWidth = 1.5, g.beginPath(); if (o.tree) g.arc(x, z, 5, 0, TAU); else { g.save(), g.translate(x, z), g.rotate(y), g.rect(-6, -5, 12, 10), g.moveTo(-4, -5), g.lineTo(0, -10), g.lineTo(4, -5), g.restore(); } g.fill(), g.stroke(); });
    for (const q of handles()) { g.fillStyle = '#fff', g.strokeStyle = '#c4441f', g.lineWidth = 2, g.beginPath(); if (q[3]) { const o = object(S.sel), a = Array.isArray(o) ? [o[0], o[2]] : o.at ? [o.at[0], o.at[2]] : [o.x, o.z]; g.moveTo(X(a[0]), Z(a[1])), g.lineTo(X(q[1]), Z(q[2])), g.stroke(), g.beginPath(), g.arc(X(q[1]), Z(q[2]), 6, 0, TAU); } else g.rect(X(q[1]) - 5, Z(q[2]) - 5, 10, 10); g.fill(), g.stroke(); }
    const m = [5, 10, 25, 50, 100].find(v => v * k > 50) ?? 100;
    g.fillStyle = '#fff', g.fillRect(12, h - 14, m * k, 2), g.font = '11px system-ui', g.textAlign = 'left', g.fillText(m + ' m', 12, h - 19);
  },
};
function size() {
  const r = window.devicePixelRatio || 1; w = c.clientWidth, h = c.clientHeight;
  if (c.width !== Math.round(w * r) || c.height !== Math.round(h * r)) c.width = Math.round(w * r), c.height = Math.round(h * r);
  g.setTransform(r, 0, 0, r, 0, 0), k = Math.max(Math.min(w, h) / 256, .1) * zoom;
}
function tag(x, z, s, on) { g.fillStyle = on ? '#e8603c' : '#14161acc', g.beginPath(), g.arc(x, z, 9, 0, TAU), g.fill(), g.fillStyle = '#fff', g.font = '12px system-ui', g.textAlign = 'center', g.textBaseline = 'middle', g.fillText(s, x, z + .5), g.textBaseline = 'alphabetic'; }
let rc;
function relief() { // while the ground is being dragged: height as colour, before any baking
  rc ??= Object.assign(document.createElement('canvas'), {width: 128, height: 128});
  const q = rc.getContext('2d'), im = q.createImageData(128, 128), H = S.heights;
  for (let i = 0; i < 16384; i++) { const v = H[i], s = 1 + Math.max(-.6, Math.min(.6, (v - H[Math.max(0, i - 1)]) * .35)), a = v < 0 ? [30, 80 + v * 5, 120 + v * 4] : v < 1 ? [190, 176, 130] : [80 + v * 2.4, 120 + v * 1.6, 60 + v * 2.4]; for (let j = 0; j < 3; j++) im.data[i * 4 + j] = a[j] * s; im.data[i * 4 + 3] = 255; }
  q.putImageData(im, 0, 0);
  return rc;
}
