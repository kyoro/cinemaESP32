// The modeler: a model is a list of simple parts. Fewer triangles are faster; the baker drops everything the camera never sees.
import {$, L, button, check, colour, el, group, num, pick, xyz} from './ui.js';
import {READY, S, changed, labels as appLabels, name, page} from './app.js';
const SHAPES = {box: ['box', '箱'], cylinder: ['cylinder', '円柱'], cone: ['cone', '円錐'], sphere: ['sphere', '球'], gable: ['gable roof', '切妻屋根'], hip: ['hip roof', '寄棟屋根'], wedge: ['wedge', '片流れ']};
let gl, prog, buf, count = 0, data = null, cur = null, part = -1, mode = 'move', yaw = .6, pitch = .35, dist = 14, focus = [0, 1.5, 0], drag = null, V = null, P = null;
const model = () => S.doc?.models[cur], parts = () => model()?.parts ?? [], sel = () => parts()[part];
const mul = (a, b) => { const o = new Float32Array(16); for (let i = 0; i < 4; i++) for (let j = 0; j < 4; j++) for (let k = 0; k < 4; k++) o[i * 4 + j] += b[i * 4 + k] * a[k * 4 + j]; return o; };
const eye = () => [focus[0] + dist * Math.cos(pitch) * Math.sin(yaw), focus[1] + dist * Math.sin(pitch), focus[2] - dist * Math.cos(pitch) * Math.cos(yaw)];
const norm = v => { const l = Math.hypot(...v) || 1; return v.map(a => a / l); }, cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]], dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2], sub = (a, b) => a.map((v, i) => v - b[i]);
function camera() { // the engine is left-handed: x to the right when looking along +z
  const e = eye(), f = norm(sub(focus, e)), r = norm(cross([0, 1, 0], f)), u = cross(f, r), c = $('gl'), q = c.clientWidth / Math.max(1, c.clientHeight), t = 1.7, n = .1, z = 400;
  return {e, f, r, u, m: mul(new Float32Array([t / q, 0, 0, 0, 0, t, 0, 0, 0, 0, (z + n) / (z - n), 1, 0, 0, -2 * z * n / (z - n), 0]), new Float32Array([r[0], u[0], f[0], 0, r[1], u[1], f[1], 0, r[2], u[2], f[2], 0, -dot(r, e), -dot(u, e), -dot(f, e), 1])), t, q};
}
const project = p => { const m = V.m, o = [0, 1, 2, 3].map(i => m[i] * p[0] + m[4 + i] * p[1] + m[8 + i] * p[2] + m[12 + i]), c = $('gl'); return [(o[0] / o[3] * .5 + .5) * c.clientWidth, (.5 - o[1] / o[3] * .5) * c.clientHeight, o[3]]; };
function rebuild() {
  data = null, count = 0;
  if (model() && parts().length) {
    const M = S.M, a = M.stringToNewUTF8(JSON.stringify(S.doc.models)), b = M.stringToNewUTF8(cur), p = M._model(a, b);
    M._free(a), M._free(b);
    if (p) count = M.HEAPF32[p / 4], data = M.HEAPF32.slice(p / 4 + 1, p / 4 + 1 + count * 11);
    else $('modelcount').textContent = M.UTF8ToString(M._text());
  }
  if (data) $('modelcount').textContent = L(`${count / 3} triangles before baking; those nobody sees are dropped.`, `三角形 ${count / 3} 個（計算前）。見えないものは計算時に消えます。`) + (count / 3 > 2500 ? L(' That is a lot for this board.', ' この基板には多めです。') : '');
  else if (!parts().length) $('modelcount').textContent = '';
  gl.bindBuffer(gl.ARRAY_BUFFER, buf), gl.bufferData(gl.ARRAY_BUFFER, data ?? new Float32Array(0), gl.DYNAMIC_DRAW), draw();
}
const VS = `attribute vec3 p, n, c; attribute vec2 e; uniform mat4 m; uniform float s; varying vec3 v; void main() { gl_Position = m * vec4(p, 1.); vec3 l = c * (vec3(.42, .5, .66) * (.62 + .38 * n.y) + vec3(1.5, 1.35, 1.1) * max(0., dot(n, normalize(vec3(-.5, .75, -.55)))));
  if (e.x > 0.) l = c * 1.6; v = pow(l, vec3(.4545)); if (abs(e.y - s) < .5) v = mix(v, vec3(1., .55, .3), .28); }`, FS = 'precision mediump float; varying vec3 v; void main() { gl_FragColor = vec4(v, 1.); }';
function setup() {
  gl = $('gl').getContext('webgl', {antialias: true});
  const sh = (t, s) => { const o = gl.createShader(t); gl.shaderSource(o, s), gl.compileShader(o); return o; };
  prog = gl.createProgram(), gl.attachShader(prog, sh(gl.VERTEX_SHADER, VS)), gl.attachShader(prog, sh(gl.FRAGMENT_SHADER, FS));
  ['p', 'n', 'c', 'e'].forEach((a, i) => gl.bindAttribLocation(prog, i, a)), gl.linkProgram(prog), buf = gl.createBuffer(), P = gl.createBuffer();
}
function bind(b) { gl.bindBuffer(gl.ARRAY_BUFFER, b), [[3, 0], [3, 12], [3, 24], [2, 36]].forEach(([n, o], i) => (gl.enableVertexAttribArray(i), gl.vertexAttribPointer(i, n, gl.FLOAT, false, 44, o))); }
function draw() {
  if (S.page !== 'model' || !gl) return;
  const c = $('gl'), r = devicePixelRatio || 1, w = Math.round(c.clientWidth * r), h = Math.round(c.clientHeight * r);
  if (c.width !== w || c.height !== h) c.width = w, c.height = h;
  V = camera(), gl.viewport(0, 0, w, h), gl.clearColor(.13, .15, .18, 1), gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT), gl.enable(gl.DEPTH_TEST), gl.useProgram(prog);
  gl.uniformMatrix4fv(gl.getUniformLocation(prog, 'm'), false, V.m), gl.uniform1f(gl.getUniformLocation(prog, 's'), part);
  const g = []; // a grid of metres
  for (let i = -10; i <= 10; i++) for (const q of [[i, -10, i, 10], [-10, i, 10, i]]) for (const [x, z] of [[q[0], q[1]], [q[2], q[3]]]) g.push(x, 0, z, 0, 1, 0, ...(i ? [.05, .055, .065] : [.2, .1, .06]), 1, -9);
  bind(P), gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(g), gl.DYNAMIC_DRAW), gl.drawArrays(gl.LINES, 0, g.length / 11);
  if (count) bind(buf), gl.drawArrays(gl.TRIANGLES, 0, count);
  gizmo(r, w, h);
}
const AXES = [[1, 0, 0], [0, 1, 0], [0, 0, 1]], COL = ['#ff6b5e', '#7fd36b', '#6aa8ff'];
const origin = () => { const p = sel(), a = p.at ?? [0, 0, 0]; return mode === 'move' ? a : [a[0], a[1] + (p.size?.[1] ?? 1) / 2, a[2]]; };
const arm = () => dist * .13;
function ends() { const o = origin(); return (mode === 'turn' ? [0] : [0, 1, 2]).map(i => ({i, at: project(mode === 'turn' ? [o[0] + arm() * Math.cos(-(turnY()) * Math.PI / 180), o[1], o[2] + arm() * Math.sin(-(turnY()) * Math.PI / 180)] : o.map((v, k) => v + AXES[i][k] * arm()))})); }
const turnY = () => { const t = sel().turn; return Array.isArray(t) ? t[1] : t ?? 0; };
function gizmo(r, w, h) {
  const c = $('gizmo'), g = c.getContext('2d');
  c.width = w, c.height = h, g.scale(r, r), g.font = '12px system-ui';
  const man = project([4, 1.7, 0]), foot = project([4, 0, 0]); // for scale
  if (man[2] > 0) { g.strokeStyle = '#ffffff50', g.lineWidth = 2, g.beginPath(), g.moveTo(foot[0], foot[1]), g.lineTo(man[0], man[1]), g.stroke(), g.beginPath(), g.arc(man[0], man[1], Math.max(2, (foot[1] - man[1]) * .08), 0, 7), g.stroke(), g.fillStyle = '#ffffff70', g.fillText(L('1.7 m', '身長1.7m'), man[0] + 8, man[1] + 4); }
  if (!sel()) return;
  const o = project(origin());
  for (const e of ends()) { g.strokeStyle = g.fillStyle = mode === 'turn' ? '#ffd34d' : COL[e.i], g.lineWidth = 3, g.beginPath(), g.moveTo(o[0], o[1]), g.lineTo(e.at[0], e.at[1]), g.stroke(), g.beginPath(), mode === 'size' ? g.rect(e.at[0] - 6, e.at[1] - 6, 12, 12) : g.arc(e.at[0], e.at[1], 7, 0, 7), g.fill(); }
}
function ray(px, py) { const c = $('gl'), x = (px / c.clientWidth * 2 - 1) * V.q / V.t, y = (1 - py / c.clientHeight * 2) / V.t; return norm([0, 1, 2].map(i => V.f[i] + V.r[i] * x + V.u[i] * y)); }
function pickPart(px, py) {
  const d = ray(px, py), o = V.e; let best = 1e9, hit = -1;
  for (let i = 0; i < count; i += 3) {
    const v = k => data.subarray((i + k) * 11, (i + k) * 11 + 3), a = v(0), e1 = [v(1)[0] - a[0], v(1)[1] - a[1], v(1)[2] - a[2]], e2 = [v(2)[0] - a[0], v(2)[1] - a[1], v(2)[2] - a[2]], p = cross(d, e2), det = dot(e1, p);
    if (Math.abs(det) < 1e-9) continue;
    const s = [o[0] - a[0], o[1] - a[1], o[2] - a[2]], u = dot(s, p) / det, q = cross(s, e1), w = dot(d, q) / det, t = dot(e2, q) / det;
    if (u >= 0 && w >= 0 && u + w <= 1 && t > 0 && t < best) best = t, hit = data[i * 11 + 10];
  }
  return hit;
}
const done = (rebuildFields = false, key = 'm') => { changed('bake', false, key), rebuild(); if (rebuildFields) fields(), list(); };
const now = () => done(true, ''), soft = () => done(false);
function list() {
  $('parts').replaceChildren(...parts().map((p, i) => { const li = el('li', {className: i === part ? 'sel' : ''}, el('i', {className: 'dot', style: 'background:' + (p.color ?? '#b0a090')}), el('span', {}, p.name || (p.shape === 'mesh' ? L('imported', '取り込み') : L(...(SHAPES[p.shape ?? 'box'] ?? [p.shape, p.shape]))))); li.onclick = () => choose(i); return li; }));
}
function choose(i) { part = i, list(), fields(), draw(); }
function fields() {
  const p = sel(), f = $('partfields');
  if (!p) return void f.replaceChildren(el('p', {className: 'hint'}, model() ? L('Add a shape on the left, then drag its handles. Sizes are metres.', '左で形を足し、つまみをドラッグします。単位はメートル。') : L('Make a new model or choose one on the left.', '左で新しいモデルを作るか、既存のものを選びます。')));
  const s = p.shape ?? 'box', r = (p.repeat ??= undefined), faces = p.faces ?? 'nswetb', rep = p.repeat;
  delete p.repeat; if (rep) p.repeat = rep;
  f.replaceChildren(...[
    s === 'mesh' ? el('p', {className: 'hint'}, L(`Imported, ${p.tris.length / 3} triangles`, `取り込み、三角形${p.tris.length / 3}個`)) : pick(L('shape', '形'), p, 'shape', 'box', Object.entries(SHAPES).map(([k, v]) => [k, L(...v)]), now),
    xyz(L('position', '位置'), p, 'at', [0, 0, 0], .1, soft), xyz(L(/cyl|cone/.test(s) ? 'width, height, top' : 'size', /cyl|cone/.test(s) ? '直径・高さ・上径' : '大きさ'), p, 'size', [1, 1, 1], .1, soft),
    (() => { const v = {t: Array.isArray(p.turn) ? p.turn : [0, p.turn ?? 0, 0]}; return xyz(L('turn (°)', '回転 (°)'), v, 't', v.t, 5, () => { p.turn = v.t[0] || v.t[2] ? v.t : v.t[1], soft(); }); })(),
    colour(L('colour', '色'), p, 'color', '#b0a090', () => { soft(), list(); }), /gable|hip|wedge/.test(s) ? colour(L('gable wall', '妻壁の色'), p, 'side', p.color ?? '#b0a090', soft) : null,
    num(L('shines', '光る'), p, 'glow', 0, 0, 100, 1, soft, L('Lights the ground around it. 20 is a window, 80 a lantern.', '周りの地面を照らします。窓は20、灯籠は80くらい。')),
    /cyl|cone|sphere/.test(s) ? num(L('sides', '面の数'), p, 'sides', 10, 3, 32, 1, soft, L('8 is enough for a post', '柱なら8で十分')) : null,
    s === 'mesh' ? null : num(L('fineness of light', '光の細かさ'), p, 'div', 1, 1, 10, 1, soft, L('More points for baked shadows; flat areas are merged again.', '焼き付ける影の細かさ。平らな所は自動でまとめ直します。')),
    s === 'box' ? el('div', {className: 'f two'}, L('faces', '面'), el('span', {}, ...'nswetb'.split('').map(q => { const c = el('input', {type: 'checkbox', checked: faces.includes(q)}); c.onchange = () => { const v = 'nswetb'.split('').filter(k => (k === q ? c.checked : faces.includes(k))).join(''); v && (p.faces = v), now(); }; return el('label', {title: q}, c, {n: L('back', '奥'), s: L('front', '前'), w: L('left', '左'), e: L('right', '右'), t: L('top', '上'), b: L('bottom', '下')}[q] + ' '); }))) : null,
    pick(L('mirror', '鏡写し'), p, 'mirror', '', [['', L('no', 'なし')], ['x', L('left and right', '左右')], ['z', L('front and back', '前後')], ['xz', L('all four corners', '四隅')]], now),
    check(L('repeat', '繰り返す'), {r: !!rep}, 'r', !!rep, () => { rep ? delete p.repeat : (p.repeat = {n: 4, step: [1, 0, 0]}), now(); }), ...(rep ? [num(L('how many', '個数'), rep, 'n', 1, 1, 40, 1, soft), xyz(L('step', '間隔'), rep, 'step', [0, 0, 0], .1, soft), num(L('turn each (°)', '1個ごとの回転'), rep, 'turn', 0, -180, 180, 1, soft)] : []),
    el('div', {className: 'row'}, button(L('Duplicate', '複製'), modeler.duplicate), button(L('Delete', '削除'), modeler.remove))].filter(Boolean));
}
const fresh = base => { let k = base, n = 2; while (S.doc.models[k] || READY.includes(k)) k = base + n++; return k; };
export const modeler = {
  init() {
    setup();
    const c = $('gl');
    new ResizeObserver(draw).observe(c);
    c.oncontextmenu = e => e.preventDefault();
    c.onwheel = e => { e.preventDefault(), dist = Math.min(80, Math.max(1.5, dist * Math.exp(e.deltaY * .001))), draw(); };
    c.onpointerdown = e => {
      const b = c.getBoundingClientRect(), x = e.clientX - b.left, y = e.clientY - b.top;
      c.setPointerCapture(e.pointerId), c.focus();
      const h = sel() && e.button === 0 && ends().find(q => Math.hypot(q.at[0] - x, q.at[1] - y) < 13);
      if (h) { const o = project(origin()), p = sel(); drag = {axis: h.i, x, y, dir: [h.at[0] - o[0], h.at[1] - o[1]], at: [...(p.at ?? [0, 0, 0])], size: [...(p.size ?? [1, 1, 1])], turn: turnY(), o}; }
      else drag = {x, y, yaw, pitch, focus: [...focus], pan: e.button === 2 || e.shiftKey, moved: 0};
    };
    c.onpointermove = e => {
      if (!drag) return;
      const b = c.getBoundingClientRect(), x = e.clientX - b.left, y = e.clientY - b.top, dx = x - drag.x, dy = y - drag.y;
      if ('axis' in drag) {
        const p = sel(), l2 = drag.dir[0] ** 2 + drag.dir[1] ** 2 || 1, snap = e.altKey ? .01 : .1, r = v => +(Math.round(v / snap) * snap).toFixed(3), a = drag.axis;
        if (mode === 'turn') { const t = Math.round((drag.turn - (Math.atan2(y - drag.o[1], x - drag.o[0]) - Math.atan2(drag.y - drag.o[1], drag.x - drag.o[0])) * -180 / Math.PI * (pitch > 0 ? 1 : -1)) / (e.altKey ? 1 : 5)) * (e.altKey ? 1 : 5); Array.isArray(p.turn) ? (p.turn[1] = t) : (p.turn = t); }
        else { const m = (dx * drag.dir[0] + dy * drag.dir[1]) / l2 * arm(); if (mode === 'move') p.at = [...drag.at], p.at[a] = r(drag.at[a] + m); else p.size = [...drag.size], p.size[a] = Math.max(.02, r(drag.size[a] + m * (a === 1 ? 1 : 2))); }
        return soft();
      }
      drag.moved += Math.abs(dx) + Math.abs(dy);
      if (drag.pan) { const k = dist / c.clientHeight * 1.2; focus = drag.focus.map((v, i) => v - V.r[i] * dx * k + V.u[i] * dy * k); }
      else yaw = drag.yaw - dx * .008, pitch = Math.min(1.5, Math.max(-.2, drag.pitch + dy * .008));
      draw();
    };
    c.onpointerup = c.onpointercancel = () => { if (drag && 'axis' in drag) fields(); else if (drag && drag.moved < 5) choose(pickPart(drag.x, drag.y)); drag = null; };
    $('objfile').onchange = e => { modeler.importObj([...e.target.files]), (e.target.value = ''); };
  },
  labels() {
    $('shapes').replaceChildren(...Object.entries(SHAPES).map(([k, v]) => button('+ ' + L(...v), () => { if (!model()) modeler.create(); const q = sel(); parts().push({shape: k, at: q ? [q.at?.[0] ?? 0, +((q.at?.[1] ?? 0) + (q.size?.[1] ?? 1)).toFixed(3), q.at?.[2] ?? 0] : [0, 0, 0], size: /roof|gable|hip|wedge/.test(k) ? [4, 1.5, 3] : /cyl/.test(k) ? [1, 2, 1] : [1, 1, 1], color: '#b08a60'}), part = parts().length - 1, now(); })), button(L('Import OBJ…', 'OBJを取り込む…'), () => $('objfile').click()));
    $('modes').replaceChildren(...[['move', 'Move', '移動'], ['size', 'Size', '大きさ'], ['turn', 'Turn', '回転']].map(([k, en, ja]) => { const b = button(L(en, ja), () => { mode = k, modeler.labels(), draw(); }, mode === k ? 'main' : ''); return b; }));
    $('glhint').textContent = L('Click a part to choose it. Drag to turn the view, right-drag to move it, wheel to zoom. Handles snap to 0.1 m; Alt is finer.', 'クリックで部品を選択。ドラッグで視点を回し、右ドラッグで移動、ホイールで拡大。つまみは0.1m刻み、Altで細かく。');
    modeler.bar();
  },
  bar() {
    const m = S.doc?.models ?? {}, s = el('select', {}, el('option', {value: ''}, L('choose a model', 'モデルを選ぶ')), ...Object.keys(m).map(k => el('option', {value: k}, k)));
    s.value = cur && m[cur] ? cur : '', s.onchange = () => modeler.open(s.value);
    $('modelbar').replaceChildren(s, button(L('New', '新規'), () => modeler.create()), ...(m[cur] ? [button(L('Rename', '名前'), () => { const n = prompt(L('Name (letters, digits and _)', '名前（英数字と _）'), cur)?.trim(); if (!n || n === cur) return; if (!/^\w+$/.test(n) || m[n] || READY.includes(n)) return alert(L('This name cannot be used.', 'この名前は使えません。')); S.doc.models = Object.fromEntries(Object.entries(m).map(([k, v]) => [k === cur ? n : k, v])), S.doc.items.forEach(i => i.model === cur && (i.model = n)), cur = n, now(), modeler.bar(), appLabels(); }),
      button(L('Place in scene', 'シーンに置く'), () => { const c = S.doc.camera.kind === 'orbit' ? S.doc.camera.at : null; S.doc.items.push({model: cur, x: c?.[0] ?? 128, z: c?.[1] ?? 100}), S.sel = {kind: 'item', i: S.doc.items.length - 1}, S.section = 'things', changed('bake'), page('scene'); }, 'main')] : []));
  },
  create(n) { cur = fresh(n ?? 'model'), S.doc.models[cur] = {parts: []}, part = -1, modeler.bar(), list(), fields(), rebuild(), appLabels(); },
  open(k) {
    cur = k || null, part = -1;
    modeler.bar(), list(), fields(), rebuild();
    if (count) { let lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9]; for (let i = 0; i < count; i++) for (let j = 0; j < 3; j++) lo[j] = Math.min(lo[j], data[i * 11 + j]), hi[j] = Math.max(hi[j], data[i * 11 + j]); focus = lo.map((v, i) => (v + hi[i]) / 2), dist = Math.max(4, Math.hypot(...sub(hi, lo)) * 1.5); }
    draw();
  },
  show() { if (!model()) cur = Object.keys(S.doc.models)[0] ?? null; modeler.labels(), modeler.open(cur); },
  refresh() { if (S.page === 'model') { if (!model()) cur = Object.keys(S.doc.models)[0] ?? null, part = -1; if (part >= parts().length) part = -1; modeler.bar(), list(), fields(), rebuild(); } },
  remove() { if (sel()) parts().splice(part, 1), part = Math.min(part, parts().length - 1), now(); },
  duplicate() { if (!sel()) return; const c = structuredClone(sel()); c.at = [...(c.at ?? [0, 0, 0])], c.at[0] = +(c.at[0] + .5).toFixed(2), parts().push(c), part = parts().length - 1, now(); },
  async importObj(files) { // y up, as Blender writes it by default; colours from the .mtl or from the vertices
    const obj = files.find(f => /\.obj$/i.test(f.name)); if (!obj) return;
    const kd = {}, hexa = c => '#' + c.map(v => Math.round(255 * Math.min(1, Math.max(0, +v)) ** (1 / 2.2)).toString(16).padStart(2, '0')).join('');
    for (const f of files.filter(q => /\.mtl$/i.test(q.name))) { let m = ''; for (const l of (await f.text()).split('\n')) { const w = l.trim().split(/\s+/); if (w[0] === 'newmtl') m = w[1]; if (w[0] === 'Kd') kd[m] = hexa(w.slice(1, 4)); } }
    const v = [], vc = [], tris = [], colors = []; let mat = '';
    for (const l of (await obj.text()).split('\n')) {
      const w = l.trim().split(/\s+/);
      if (w[0] === 'v') v.push(+w[1], +w[2], -w[3]), vc.push(w.length >= 7 ? hexa(w.slice(4, 7)) : null); // right-handed to left-handed
      if (w[0] === 'usemtl') mat = w[1];
      if (w[0] === 'f') { const q = w.slice(1).map(s => { const i = parseInt(s); return i < 0 ? v.length / 3 + i : i - 1; }); for (let i = 1; i + 1 < q.length; i++) tris.push(q[0], q[i], q[i + 1]), colors.push(kd[mat] ?? vc[q[0]] ?? '#b0a090'); }
    }
    if (!tris.length || tris.length > 60000) return alert(tris.length ? L('More than 20000 triangles. Reduce the model first (Blender: Decimate).', '三角形が2万個を超えています。先に減らしてください（BlenderのDecimateなど）。') : L('No faces in this file.', 'このファイルには面がありません。'));
    let lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9]; v.forEach((q, i) => { lo[i % 3] = Math.min(lo[i % 3], q), hi[i % 3] = Math.max(hi[i % 3], q); });
    const s = Math.max(...sub(hi, lo)), k = s > 40 || s < .2 ? 4 / s : 1, verts = v.map((q, i) => +((q - (i % 3 === 1 ? lo[1] : (lo[i % 3] + hi[i % 3]) / 2)) * k).toFixed(3));
    if (!model()) modeler.create(obj.name.replace(/\.obj$/i, '').replace(/\W/g, '_').toLowerCase() || 'import');
    parts().push({shape: 'mesh', at: [0, 0, 0], size: [1, 1, 1], color: colors[0], verts, tris, colors}), part = parts().length - 1, now(), modeler.open(cur), choose(parts().length - 1);
  },
};
