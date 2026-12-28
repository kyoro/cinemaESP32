// The scene page: the picture of the board, a map to drag things on, and the fields of the scene.json.
import {$, L, button, check, colour, download, el, group, lang, num, parse, pick, print, text, xyz} from './ui.js';
import {map} from './map.js';
import {modeler} from './modeler.js';

export const READY = ['torii', 'pagoda', 'stone_lantern', 'farmhouse', 'arched_bridge', 'boat', 'lantern_boat', 'floating_lantern'];
const TREES = ['cherry', 'maple', 'broad', 'willow', 'bush', 'bare', 'pine', 'cedar'], FEATURES = ['hill', 'island', 'lake', 'flat', 'mountains', 'river'];
const EFFECTS = ['petals', 'maple_leaves', 'snow', 'fireflies', 'fireworks', 'fish'];
const NAMES = {
  torii: '鳥居', pagoda: '五重塔', stone_lantern: '石灯籠', farmhouse: '合掌造り', arched_bridge: '太鼓橋', boat: '小舟', lantern_boat: '灯りの舟', floating_lantern: '灯籠流し', cherry: '桜', maple: '紅葉', broad: '広葉樹', willow: '柳', bush: '低木', bare: '枯れ木', pine: '松', cedar: '杉',
  hill: '丘', island: '島', lake: '湖', flat: '平地', mountains: '山並み', river: '川', petals: '花びら', maple_leaves: '落ち葉', snow: '雪', fireflies: '蛍', fireworks: '花火', fish: '魚の波紋', dawn: '夜明け', day: '昼', golden: '夕暮れ', moonlight: '月夜', snowlight: '雪明かり',
  grass: '草', autumn: '落ち葉', sand: '砂', hills: '山', volcano: '火山', none: 'なし', glide: '漂う', orbit: '周回', path: '経路', lake_: '湖の小屋', torii_: '湖の鳥居', lanterns_: '灯籠の夜', village_: '雪の村', empty_: '空の土地'};
export const name = k => (lang.now === 'ja' && NAMES[k]) || k.replace(/_/g, ' ').trim();
const names = a => a.map(k => [k, name(k)]);

export const S = {doc: null, sel: null, M: null, section: 'land', playing: true, t: 4, trees: [], ground: null, page: 'scene', file: 'scene.json'};
const past = [], future = [];
let last = '', lastKind = '', lastAt = 0, cost = null;

// ---------------------------------------------------------------- the document
const DEFAULTS = {look: {}, terrain: {}, ground: {}, far: {}, trees: {}, models: {}, items: [], plants: [], grass: {}, camera: {}, effects: []};
export function load(doc, file) {
  for (const k in DEFAULTS) doc[k] ??= structuredClone(DEFAULTS[k]);
  doc.terrain.features ??= [];
  S.doc = doc, S.sel = null, S.file = file ?? S.file;
  last = print(doc);
  refresh(), dirty('bake');
}
function open(source, file) {
  try { const d = parse(source); if (typeof d !== 'object' || !d) throw Error('not an object'); past.push(last), future.length = 0; load(d, file); return true; }
  catch (e) { alert(L('This is not a scene file: ', 'シーンファイルとして読めません: ') + e.message); return false; }
}
// what: 'live' = look, camera, effects (no baking needed), 'bake' = everything else
export function changed(what = 'bake', rebuild = false, key = '') {
  const now = print(S.doc);
  if (now === last) return;
  if (key !== lastKind || !key || performance.now() - lastAt > 900) past.push(last), past.length > 200 && past.shift();
  lastKind = key, lastAt = performance.now(), future.length = 0, last = now;
  try { localStorage.cinemaScene = now; } catch { /* too large for the browser's store */ }
  if (rebuild) refresh(); else buttons();
  dirty(what);
}
function step(from, to) {
  if (!from.length) return;
  to.push(last), last = from.pop(), S.doc = JSON.parse(last), S.sel = null, lastKind = '';
  refresh(), dirty('bake');
}
const buttons = () => { $('undo').disabled = !past.length, $('redo').disabled = !future.length; };

// ---------------------------------------------------------------- baking: a draft at once, the real thing when you pause
let draft, final, id = 0, shown = 0, timer, idle, assets = null;
const worker = () => { const w = new Worker('worker.js'); w.onmessage = baked; w.busy = false; return w; };
function dirty(what) {
  const s = S.M.stringToNewUTF8(last);
  const ok = S.M._apply(s);
  if (!ok && what === 'live') problems([{type: 'error', text: S.M.UTF8ToString(S.M._text())}]);
  const h = S.M._heights(s, 128);
  if (h) S.heights = S.M.HEAPF32.slice(h / 4, h / 4 + 128 * 128);
  S.M._free(s);
  map.path(), map.draw();
  id++, assets = null, clearTimeout(timer), clearTimeout(idle);
  if (final.busy) final.terminate(), final = worker();
  $('busy').textContent = what === 'bake' ? L('drafting…', '下書き中…') : '';
  if (what === 'bake') timer = setTimeout(runDraft, 120);
  idle = setTimeout(runFinal, what === 'bake' ? 1500 : 900);
}
function runDraft() {
  if (draft.busy) return void (timer = setTimeout(runDraft, 60));
  draft.busy = true, draft.postMessage({id, text: last, draft: true});
}
function runFinal() { final.busy = true, $('busy').textContent = L('lighting…', '光を計算中…'), final.postMessage({id, text: last, draft: false}); }
function baked({data: r}) {
  (r.draft ? draft : final).busy = false;
  if (r.id !== id && !(r.draft && r.id > shown)) return;
  if (r.id === id || !r.ok) problems(r.lines.filter(l => l.type === 'error' || l.type === 'warning'), r);
  if (!r.ok) return void ($('busy').textContent = L('not baked', '計算できません'));
  shown = r.id;
  show(r.assets);
  if (r.draft) return;
  assets = r.assets, S.check = r.check, S.pack = r.pack;
  $('busy').textContent = '';
  meters();
  if (waiting) waiting(), waiting = null;
}
function show(a) {
  const M = S.M;
  M.HEAPU8.set(a, M._allocate(a.length));
  M._start(S.t);
  const s = M.stringToNewUTF8(last); // look and camera may have moved on
  M._apply(s), M._free(s);
  S.live = true;
  const g = M._ground_map();
  S.ground = new ImageData(M.HEAPU8.slice(g, g + 256 * 256 * 4).constructor === Uint8Array ? new Uint8ClampedArray(M.HEAPU8.slice(g, g + 262144).buffer) : null, 256);
  const n = M._tree_count(), p = M._tree_list() / 4;
  S.trees = [];
  for (let i = 0; i < n; i++) S.trees.push([M.HEAPF32[p + i * 6], M.HEAPF32[p + i * 6 + 2]]);
  map.path(), map.ground(), map.draw();
}
let waiting = null;
const whenBaked = () => new Promise(ok => { if (assets) return ok(); waiting = ok; if (!final.busy) clearTimeout(idle), runFinal(); });

function problems(list, r) {
  const u = $('problems');
  u.replaceChildren(...list.map(p => el('li', {className: p.type}, p.text)));
  const c = r?.check;
  if (!c) return;
  const add = (cls, s, f, label) => u.append(el('li', {className: cls}, s, f ? button(label, f) : null));
  if (c.lowest < 14) add('warning', L(`slowest moment about ${c.lowest.toFixed(0)} fps. Plant fewer trees near the camera or simplify models there.`, `最も重い瞬間で約${c.lowest.toFixed(0)}fps。カメラ付近の木を減らすか、モデルを簡単にしてください。`), () => seek(c.at), L('show', '表示'));
  if (c.over) add('error', L('too much for the board: ', '実機の上限を超えています: ') + c.over);
  if (c.still > .3) add('warning', L(`${(c.still * 100).toFixed(0)} % of the picture hardly changes and could burn in: move the camera more.`, `画面の${(c.still * 100).toFixed(0)}%がほとんど動かず、焼き付きの恐れがあります。カメラをもっと動かしてください。`));
  if (S.pack?.kb > 2800) add('error', L('the pack is larger than 2800 KB', 'データが2800KBを超えています'));
}
const smooth = {ms: 0};
function meters() {
  const w = S.M.HEAPF64.subarray(S.M._work() / 8, S.M._work() / 8 + 8);
  let ms = cost.base_ms;
  cost.ns.forEach((n, i) => (ms += w[i] * n / 1e6));
  smooth.ms = smooth.ms ? smooth.ms * .9 + ms * .1 : ms;
  const fps = 1000 / smooth.ms, one = (label, v, part, tip) => el('div', {className: 'meter' + (part > 1 ? ' bad' : part > .85 ? ' warn' : ''), title: tip ?? ''}, label, el('b', {}, v), el('i', {}, el('s', {style: `width:${Math.min(100, part * 100)}%`})));
  $('meters').replaceChildren(
    one(L('on the board now', '実機での速さ（いま）'), fps.toFixed(0) + ' fps', smooth.ms / 70, L('Predicted from the work this frame needs; about 10 % exact.', 'このフレームの作業量からの予測。誤差は1割ほど。')),
    one(L('slowest moment', '最も重い瞬間'), S.check ? S.check.lowest.toFixed(0) + ' fps' : '…', S.check ? 1000 / S.check.lowest / 72 : 0),
    one(L('triangles', '三角形'), Math.round(w[5]) + '', w[5] / 3500),
    one(L('data', 'データ'), S.pack ? S.pack.kb + ' KB' : '…', S.pack ? Math.max(0, S.pack.kb - 2180) / 620 : 0, L('2180 KB of land and mountains, the rest for models, trees and grass. The limit is 2800 KB.', '地形と遠景で2180KB、残りがモデル・木・草。上限は2800KB。')));
}

// ---------------------------------------------------------------- the picture
const lcd = $('lcd'), ctx = lcd.getContext('2d'), touch = {down: 0, x: 0, y: 0};
let before = 0, ticks = 0;
function loop(now) {
  requestAnimationFrame(loop);
  const dt = Math.min(.1, (now - before) / 1000);
  if (dt < .03 || S.page !== 'scene' || !S.live) return; // about the pace of the board
  before = now;
  const M = S.M, p = M._frame(S.playing ? dt : 1e-5, touch.down, touch.x, touch.y);
  if (S.playing) S.t = M._now();
  ctx.putImageData(new ImageData(new Uint8ClampedArray(M.HEAPU8.buffer, p, 320 * 240 * 4).slice(), 320), 0, 0);
  if (++ticks % 8 === 0) meters(), ($('time').value = S.t % 240), ($('clock').textContent = (S.t % 240).toFixed(0) + ' s');
  if (ticks % 3 === 0) map.draw();
}
const seek = t => { S.t = t, S.M._seek(t), S.M._frame(1e-5, 0, 0, 0), map.draw(); };
const at = e => { const r = lcd.getBoundingClientRect(); touch.x = (e.clientX - r.left) / r.width * 320, touch.y = (e.clientY - r.top) / r.height * 240; };
lcd.onpointerdown = e => { lcd.setPointerCapture(e.pointerId), touch.down = 1, at(e); };
lcd.onpointermove = e => touch.down && at(e);
lcd.onpointerup = lcd.onpointercancel = () => (touch.down = 0);
$('time').oninput = () => seek(+$('time').value);
$('play').onclick = () => { S.playing = !S.playing, labels(); };

// ---------------------------------------------------------------- fields
const SECTIONS = {look: ['Light & sky', '光と空'], land: ['Land', '地形'], trees: ['Trees', '木'], things: ['Things', '物'], camera: ['Camera', 'カメラ'], effects: ['Effects', '演出'], json: ['JSON', 'JSON']};
export function select(sel) {
  S.sel = sel;
  if (sel) S.section = {feature: 'land', item: 'things', plant: 'trees', effect: 'effects', key: 'camera', camera: 'camera'}[sel.kind];
  refresh();
}
const live = () => changed('live', false, 'f'), bake = () => changed('bake', false, 'f'), redo = () => changed('bake', true);
const is = (kind, i) => S.sel?.kind === kind && S.sel.i === i;
const list = (kind, a, title) => el('ul', {className: 'list'}, ...a.map((o, i) => { const li = el('li', {className: is(kind, i) ? 'sel' : ''}, el('span', {}, title(o, i))); li.onclick = () => select({kind, i}); return li; }));
export function remove() {
  const s = S.sel; if (!s) return;
  const a = {feature: S.doc.terrain.features, item: S.doc.items, plant: S.doc.plants, effect: S.doc.effects, key: S.doc.camera.points}[s.kind];
  if (!a || (s.kind === 'key' && a.length <= 3)) return;
  a.splice(s.i, 1), S.sel = null, redo();
}
export function duplicate() {
  const s = S.sel, a = s && {feature: S.doc.terrain.features, item: S.doc.items, plant: S.doc.plants, effect: S.doc.effects}[s.kind];
  if (!a) return;
  const c = structuredClone(a[s.i]);
  if ('x' in c) c.x += 5, c.z += 5;
  a.push(c), S.sel = {kind: s.kind, i: a.length - 1}, redo();
}
const edit = () => el('div', {className: 'row'}, button(L('Duplicate', '複製'), duplicate), button(L('Delete', '削除'), remove));
const place = (o, done = bake) => [num('x', o, 'x', 128, 0, 256, .5, done), num('z', o, 'z', 128, 0, 256, .5, done)];

const PAGES = {
  look() {
    const d = S.doc.look, s = S.M.stringToNewUTF8(last), v = JSON.parse(S.M.UTF8ToString(S.M._look(s)) || '{}');
    S.M._free(s);
    const n = (en, ja, k, a, b, st, baked) => num(L(en, ja), d, k, v[k], a, b, st, baked ? bake : live), c = (en, ja, k, baked) => colour(L(en, ja), d, k, v[k], baked ? bake : live, true);
    const sky = i => { const o = {c: d.sky?.[i] ?? v.sky[i]}; return colour([L('sky: horizon', '空: 地平線'), L('sky: low', '空: 低い所'), L('sky: middle', '空: 中ほど'), L('sky: top', '空: 天頂')][i], o, 'c', o.c, () => { d.sky ??= structuredClone(v.sky), d.sky[i] = o.c, live(); }, true); };
    const preset = pick(L('mood', '雰囲気'), d, 'preset', 'day', names(['dawn', 'day', 'golden', 'moonlight', 'snowlight']), () => { S.doc.look = {preset: d.preset}, redo(); });
    return [preset, el('p', {className: 'hint'}, L('Choose a mood first; it replaces the values below.', 'まず雰囲気を選びます。下の値はすべて置き換わります。')),
      group(L('Sun or moon', '太陽・月'), false, n('direction', '方角', 'sunAz', -180, 180, 1, 1), n('height', '高さ', 'sunEl', 2, 80, 1, 1), c('light', '光', 'sun', 1), c('shade', '影の色', 'amb', 1), n('size', '大きさ', 'discSize', 0, 40, 1), c('disc', '円盤', 'disc'), n('halo', '周りの輝き', 'glowAmp', 0, 1, .01), c('halo colour', '輝きの色', 'glow'), n('rays', '光の筋', 'rays', 0, 1, .01), n('stars', '星', 'stars', 0, 1, .05), check(L('it is the moon', '月にする'), d, 'moon', v.moon, live)),
      group(L('Sky', '空'), false, sky(3), sky(2), sky(1), sky(0), n('clouds', '雲', 'cloudAmt', 0, 1, .01), n('cloud speed', '雲の速さ', 'cloudSpeed', 0, 3, .05), c('clouds, lit', '雲の明部', 'cloudLit'), c('clouds, dark', '雲の暗部', 'cloudDark')),
      group(L('Air', '空気'), false, c('haze', 'かすみの色', 'fog'), n('haze', 'かすみ', 'fogK', 0, .02, .0002), n('mist', '地表の霧', 'mist', 0, 1, .01), n('mist height', '霧の高さ', 'mistTop', 1, 30, .5), n('bloom', 'にじみ', 'bloom', 0, 1.5, .01), n('cloud shadows', '雲の影', 'shadow', 0, 200, 1)),
      group(L('Water', '水'), false, c('colour', '色', 'deep'), n('waves', '波', 'wave', 0, .06, .001), n('clearness', '透明度', 'clarity', .1, 3, .05), check(L('reflections (off is faster)', '映り込み（切ると速い）'), d, 'mirror', v.mirror, live))];
  },
  land() {
    const t = S.doc.terrain, g = S.doc.ground, f = S.doc.far, o = S.sel?.kind === 'feature' && t.features[S.sel.i];
    const base = {snow: ['#e8eef6', '#f6f8ff'], sand: ['#c8b48a', '#e0d0a8'], autumn: ['#6a7434', '#b59a48']}[g.style] ?? ['#4d7a34', '#9cb350'];
    const ranges = {hill: [12, 0, 60], island: [4, .5, 15], lake: [7, 1, 15], flat: [3, -2, 30], mountains: [42, 5, 90]}[o?.kind];
    return [list('feature', t.features, q => name(q.kind)),
      o ? group(name(o.kind), true, pick(L('kind', '種類'), o, 'kind', '', names(FEATURES), redo), ...place(o),
        ...(o.kind === 'river' ? [num('x 2', o, 'x2', 200, 0, 256, .5, bake), num('z 2', o, 'z2', 128, 0, 256, .5, bake), num(L('width', '幅'), o, 'r', 4, 1, 20, .5, bake)]
          : [num(L('radius x', '半径 x'), o, 'rx', o.r ?? 20, 2, 130, .5, bake), num(L('radius z', '半径 z'), o, 'rz', o.r ?? 20, 2, 130, .5, bake), num(o.kind === 'lake' ? L('depth', '深さ') : L('height', '高さ'), o, 'h', ...ranges, .1, bake)]),
        ['flat', 'mountains'].includes(o.kind) ? num(L('soft edge', '縁のなだらかさ'), o, 'edge', 1, .05, 3, .05, bake) : null, num(L('raggedness', '縁の乱れ'), o, 'rough', .3, 0, 1, .02, bake), edit()) : el('p', {className: 'hint'}, L('Add hills, lakes and mountains above the map, then drag them.', '地図の上のボタンで丘・湖・山を足し、ドラッグで動かします。')),
      group(L('Everywhere', '全体'), false, num(L('height', '高さ'), t, 'base', 1.6, -4, 15, .1, bake), num(L('bumps', '起伏'), t, 'rough', 2.2, 0, 15, .1, bake), num(L('small bumps', '細かい起伏'), t, 'fine', .4, 0, 2, .05, bake), num(L('height at border', '端の高さ'), t, 'border', Math.max(1.2, t.base ?? 1.6), -4, 15, .1, bake), num(L('chance', '乱数'), S.doc, 'seed', 5, 0, 96, 1, bake)),
      group(L('Ground', '地面'), false, pick(L('style', '種類'), g, 'style', 'grass', names(['grass', 'autumn', 'sand', 'snow']), () => { delete g.a, delete g.b, redo(); }), colour(L('colour 1', '色1'), g, 'a', base[0], bake), colour(L('colour 2', '色2'), g, 'b', base[1], bake), num(L('fallen leaves', '落ち葉・花'), g, 'litterAmount', g.style === 'autumn' ? .7 : 0, 0, 1, .02, bake), colour(L('their colour', 'その色'), g, 'litter', g.style === 'autumn' ? '#d8602a' : '#f6bfd0', bake)),
      group(L('Far away', '遠景'), false, pick(L('mountains', '山'), f, 'style', 'hills', names(['hills', 'volcano', 'none']), redo), num(L('height', '高さ'), f, 'height', 1100, 0, 4000, 50, bake), num(L('snow', '雪'), f, 'snow', g.style === 'snow' ? 1 : 0, 0, 1, .05, bake), f.style === 'volcano' ? num(L('direction', '方角'), f, 'volcanoAt', 8, -180, 180, 1, bake) : null)];
  },
  trees() {
    const d = S.doc, o = S.sel?.kind === 'plant' && d.plants[S.sel.i];
    const kinds = Object.entries(d.trees).map(([k, t]) => group(k, false, pick(L('kind', '種類'), t, 'kind', 'broad', names(TREES), redo),
      t.kind === 'pine' ? null : el('div', {className: 'f two'}, L('colours', '色'), el('span', {}, ...[0, 1].slice(0, t.kind === 'cedar' ? 1 : 2).map(i => { const c = el('input', {type: 'color', value: t.colors?.[i] ?? '#7a9a4c', style: 'width:48%'}); c.oninput = () => { t.colors ??= ['#5a7a3c', '#7a9a4c'], t.colors[i] = c.value, bake(); }; return c; }))),
      num(L('seed', '形の乱数'), t, 'seed', 11, 1, 99, 1, bake), num(L('height', '高さ (m)'), t, 'height', {pine: 7.5, cedar: 10, bush: 4}[t.kind] ?? 7, 2, 20, .5, bake), check(L('snow on it', '雪をかぶる'), t, 'snow', false, bake),
      button(L('Delete', '削除'), () => { delete d.trees[k], d.plants.forEach(p => (p.trees = p.trees.filter(q => q !== k))), d.plants = d.plants.filter(p => p.trees.length), d.items = d.items.filter(i => i.tree !== k), redo(); })));
    const add = el('select', {}, el('option', {value: ''}, L('+ kind of tree', '＋ 木の種類')), ...names(TREES).map(([v, t]) => el('option', {value: v}, t)));
    add.onchange = () => { let k = add.value, n = 2; while (d.trees[k]) k = add.value + n++; d.trees[k] = {kind: add.value, seed: 11 + Object.keys(d.trees).length * 5}, redo(); };
    const two = (label, key, was, st) => { const v = [...(o[key] ?? was)]; const q = i => { const n = el('input', {type: 'number', step: st, value: v[i]}); n.oninput = () => { v[i] = +n.value, o[key] = [...v], bake(); }; return n; }; return el('div', {className: 'f'}, label, q(0), q(1)); };
    return [group(L('Woods', '林'), !!o, list('plant', d.plants, p => p.trees.map(name).join(', ')), button(L('+ wood', '＋ 林'), () => { const k = Object.keys(d.trees); if (!k.length) d.trees[k[0] = 'broad'] = {kind: 'broad'}; d.plants.push({trees: [...k], density: .4, gap: 6, height: [.5, 60]}), S.sel = {kind: 'plant', i: d.plants.length - 1}, redo(); }),
      ...(o ? [...Object.keys(d.trees).map(k => { const c = el('input', {type: 'checkbox', checked: o.trees.includes(k)}); c.onchange = () => { o.trees = Object.keys(d.trees).filter(q => (q === k ? c.checked : o.trees.includes(q))), o.trees.length || (o.trees = [k]), redo(); }; return el('label', {className: 'f two'}, k, c); }),
        num(L('density', '密度'), o, 'density', .5, 0, 1, .01, bake), num(L('distance', '間隔 (m)'), o, 'gap', 5, 2, 20, .1, bake), two(L('size', '大きさ'), 'scale', [.8, 1.2], .05), two(L('ground height', '地面の高さ'), 'height', [.3, 1000], .5),
        check(L('only in an area', '範囲を決める'), {a: !!o.area}, 'a', !!o.area, () => { o.area ? delete o.area : (o.area = {x: 128, z: 128, rx: 60, rz: 60, inner: 0}), redo(); }), ...(o.area ? [...place(o.area), num(L('radius x', '半径 x'), o.area, 'rx', o.area.r ?? 60, 3, 200, 1, bake), num(L('radius z', '半径 z'), o.area, 'rz', o.area.r ?? 60, 3, 200, 1, bake), num(L('hollow', '中抜き'), o.area, 'inner', 0, 0, 1, .01, bake)] : []), edit()] : [])),
      group(L('Kinds', '木の種類'), false, add, ...kinds), group(L('Grass near the camera', 'カメラ付近の草'), false, num(L('density', '密度'), d.grass, 'density', 1, 0, 1, .05, bake), num(L('count', '本数'), d.grass, 'count', 2400, 0, 4000, 100, bake), num(L('size', '大きさ'), d.grass, 'size', 1, .3, 2, .05, bake))];
  },
  things() {
    const d = S.doc, o = S.sel?.kind === 'item' && d.items[S.sel.i];
    let more = [];
    if (o?.model) {
      const m = o.move;
      more = [pick(L('model', 'モデル'), o, 'model', '', names([...Object.keys(d.models), ...READY]), redo), ...place(o), num(L('above ground', '地面からの高さ'), o, 'y', 0, -5, 30, .1, bake), num(L('turn', '向き'), o, 'yaw', 0, -180, 180, 1, bake), num(L('size', '大きさ'), o, 'scale', 1, .1, 5, .05, bake),
        check(L('it moves', '動かす'), {m: !!m}, 'm', !!m, () => { m ? delete o.move : (o.move = {drift: [1.5, 0, 1], bob: .04, sway: 8}), redo(); }),
        ...(m ? [xyz(L('drifts (m)', '漂う幅 (m)'), m, 'drift', [0, 0, 0], .5, bake), num(L('bobs (m)', '上下 (m)'), m, 'bob', 0, 0, 1, .01, bake), num(L('sways (°)', '揺れ (°)'), m, 'sway', 0, 0, 60, 1, bake), num(L('spins (°/s)', '回転 (°/秒)'), m, 'spin', 0, -90, 90, 1, bake), num(L('light', '灯り'), m, 'glow', 0, 0, 6, .1, bake), num(L('light at', '灯りの高さ'), m, 'glowY', .5, 0, 5, .05, bake), colour(L('light colour', '灯りの色'), m, 'light', '#ff8c32', bake)] : []),
        d.models[o.model] ? button(L('Edit this model', 'このモデルを編集'), () => { modeler.open(o.model), page('model'); }) : null, edit()];
    } else if (o) more = [pick(L('tree', '木'), o, 'tree', '', Object.keys(d.trees).map(k => [k, k]), redo), ...place(o), num(L('size', '大きさ'), o, 'scale', 1, .2, 3, .05, bake), edit()];
    return [list('item', d.items, i => name(i.model ?? i.tree) + (i.move ? ' ~' : '')), o ? group(name(o.model ?? o.tree), true, ...more) : el('p', {className: 'hint'}, L('Add things above the map. Make your own in the Modeler.', '地図の上のボタンで物を置きます。自作はモデラーで。')),
      group(L('Title', '題名'), false, text(L('title', '題名'), d, 'title', live), text(L('small text', '副題'), d, 'subtitle', live), num(L('shown for (s)', '表示時間 (秒)'), d, 'seconds', 48, 10, 300, 1, live), el('p', {className: 'hint'}, L('The title is drawn by tools/cinema.py, not in this preview.', '題名はこの画面には出ず、tools/cinema.pyが描きます。')))];
  },
  camera() {
    const c = S.doc.camera, k = c.kind ?? 'orbit', w = (c.sway ??= {}), o = S.sel?.kind === 'key' && c.points?.[S.sel.i];
    const head = pick(L('movement', '動き'), c, 'kind', 'orbit', names(['glide', 'orbit', 'path']), () => { const q = here(); S.doc.camera = c.kind === 'glide' ? {kind: 'glide', at: [q[0], q[1], q[2]].map(v => +v.toFixed(1)), yaw: 0, tilt: 10} : c.kind === 'orbit' ? {kind: 'orbit', at: [128, 128], radius: 40, height: 9} : {kind: 'path', seconds: 60, points: [0, 1, 2, 3].map(i => [128 + 34 * Math.sin(i * 1.57), 9, 128 + 34 * Math.cos(i * 1.57), i * 90 + 180, 0].map(v => +v.toFixed(1)))}; S.sel = null, redo(); });
    const sw = (...a) => group(L('Sway: the picture never stands still', '揺らぎ：絵が止まらないように'), false, ...a), tilt = (o, key) => num(L('look up / down', '見上げ/見下ろし'), o, key, 0, -80, 80, 1, live);
    if (k === 'glide') { const v = {x: c.at?.[0] ?? 128, y: c.at?.[1] ?? 6, z: c.at?.[2] ?? 44}, s = () => { c.at = [v.x, v.y, v.z], live(); };
      return [head, num('x', v, 'x', 0, 24, 232, .5, s), num('z', v, 'z', 0, 24, 232, .5, s), num(L('height (m)', '高さ (m)'), v, 'y', 0, 1, 60, .1, s), num(L('direction', '向き'), c, 'yaw', 0, -180, 180, 1, live), tilt(c, 'tilt'), sw(num('x', w, 'x', 11, 0, 30, .5, live), num('z', w, 'z', 3, 0, 30, .5, live), num(L('height', '高さ'), w, 'y', .9, 0, 5, .1, live), num(L('direction', '向き'), w, 'yaw', 16, 0, 60, 1, live), num(L('up / down', '上下の向き'), w, 'tilt', 5, 0, 30, 1, live))]; }
    if (k === 'orbit') { const v = {x: c.at?.[0] ?? 128, z: c.at?.[1] ?? 128}, s = () => { c.at = [v.x, v.z], live(); };
      return [head, num(L('centre x', '中心 x'), v, 'x', 0, 40, 216, .5, s), num(L('centre z', '中心 z'), v, 'z', 0, 40, 216, .5, s), num(L('distance', '距離'), c, 'radius', 44, 5, 90, .5, live), num(L('height (m)', '高さ (m)'), c, 'height', 11, 1, 60, .1, live), num(L('one round (s)', '1周 (秒)'), c, 'seconds', 110, -400, 400, 1, live, L('negative: the other way round', 'マイナスで逆回り')), num(L('start at', '開始位置'), c, 'start', 200, 0, 360, 1, live), tilt(c, 'tilt'), sw(num(L('distance', '距離'), w, 'x', 1.5, 0, 15, .1, live), num(L('height', '高さ'), w, 'y', 2.6, 0, 10, .1, live), num(L('direction', '向き'), w, 'yaw', 10, 0, 60, 1, live), num(L('up / down', '上下の向き'), w, 'tilt', 8, 0, 30, 1, live))]; }
    const key = o && (() => { const v = {x: o[0], y: o[1], z: o[2], yaw: o[3] ?? 0, tilt: o[4] ?? 0}, s = () => { [o[0], o[1], o[2], o[3], o[4]] = [v.x, v.y, v.z, v.yaw, v.tilt], live(); }; return group(L('Point ', '点 ') + (S.sel.i + 1), true, num('x', v, 'x', 0, 24, 232, .5, s), num('z', v, 'z', 0, 24, 232, .5, s), num(L('height (m)', '高さ (m)'), v, 'y', 0, 1, 60, .1, s), num(L('direction', '向き'), v, 'yaw', 0, -360, 360, 1, s), num(L('up / down', '上下の向き'), v, 'tilt', 0, -80, 80, 1, s), button(L('Delete', '削除'), remove)); })();
    return [head, num(L('one round (s)', '1周 (秒)'), c, 'seconds', 60, 15, 400, 1, live), list('key', c.points ?? [], (p, i) => L('Point ', '点 ') + (i + 1)), button(L('+ point', '＋ 点'), () => { const p = c.points, i = S.sel?.kind === 'key' ? S.sel.i : p.length - 1, a = p[i], b = p[(i + 1) % p.length]; if (p.length < 16) p.splice(i + 1, 0, a.map((v, j) => +((v + b[j]) / 2).toFixed(1))), S.sel = {kind: 'key', i: i + 1}, redo(); }), key || null];
  },
  effects() {
    const a = S.doc.effects, o = S.sel?.kind === 'effect' && a[S.sel.i], add = el('select', {}, el('option', {value: ''}, L('+ effect', '＋ 演出')), ...names(EFFECTS).map(([v, t]) => el('option', {value: v}, t)));
    add.onchange = () => { const k = add.value; a.push(k === 'fireworks' ? {kind: k, x: 128, z: 200, w: 60, d: 20} : ['fireflies', 'fish'].includes(k) ? {kind: k, x: 128, z: 100, w: 40, d: 30} : {kind: k}), S.sel = {kind: 'effect', i: a.length - 1}, changed('live', true); };
    return [add, list('effect', a, e => name(e.kind)), o ? group(name(o.kind), true, num(L('amount', '量'), o, 'amount', 1, 0, 2, .05, live), ...('x' in o ? [...place(o, live), num(L('width', '幅'), o, 'w', 40, 2, 120, 1, live), num(L('depth', '奥行き'), o, 'd', 30, 2, 120, 1, live)] : []), edit()) : null];
  },
  json() {
    const t = el('textarea', {value: last, spellcheck: false}), m = el('p', {className: 'hint'}, L('This is the whole scene. Edit it here, or paste one that an agent wrote.', 'シーンの全体です。直接編集するか、エージェントが書いたものを貼り付けられます。'));
    t.setAttribute('aria-label', 'JSON');
    return [m, t, el('div', {className: 'row'}, button(L('Apply', '反映'), () => open(t.value), 'main'), button(L('Copy', 'コピー'), () => navigator.clipboard.writeText(t.value)))];
  },
};
export const here = (t = S.t) => { const p = S.M._camera_at(t) / 4; return S.M.HEAPF32.slice(p, p + 5); };

export function refresh() {
  $('sections').replaceChildren(...Object.keys(SECTIONS).map(k => { const b = button(L(...SECTIONS[k]), () => { S.section = k, S.sel = null, refresh(); }); b.setAttribute('aria-current', S.section === k); return b; }));
  const f = $('fields'), y = f.parentElement.scrollTop;
  f.replaceChildren(...PAGES[S.section]().filter(Boolean));
  f.parentElement.scrollTop = y;
  buttons(), map.draw(), modeler.refresh();
}

// ---------------------------------------------------------------- the frame around it
export function page(p) {
  S.page = p, $('scene').hidden = p !== 'scene', $('model').hidden = p !== 'model';
  document.querySelectorAll('#tabs button').forEach(b => b.setAttribute('aria-current', b.dataset.page === p));
  p === 'model' ? modeler.show() : (refresh(), map.draw());
}
function adder(label, options, f) {
  const s = el('select', {}, el('option', {value: ''}, label), ...options.map(([v, t]) => el('option', {value: v}, t)));
  s.onchange = () => { const v = s.value; s.value = '', f(v); };
  return s;
}
function labels() {
  document.documentElement.lang = lang.now, $('lang').value = lang.now;
  const t = {undo: ['Undo', '元に戻す'], redo: ['Redo', 'やり直す'], open: ['Open…', '開く…'], save: ['Save scene', 'シーンを保存'], board: ['Put on the board…', '実機に入れる…'], docs: ['Docs', '説明書']};
  for (const k in t) $(k).textContent = L(...t[k]);
  $('docs').href = 'https://github.com/kyoro/cinemaESP32/blob/main/' + L('docs/editor.md', 'docs/ja/editor.md');
  document.querySelector('[data-page=scene]').textContent = L('Scene', 'シーン'), document.querySelector('[data-page=model]').textContent = L('Modeler', 'モデラー');
  $('play').textContent = S.playing ? L('Pause', '一時停止') : L('Play', '再生');
  $('viewhint').textContent = L('This is the picture of the board, computed by the same code. Drag to look around, tap to see what a finger does.', '実機と同じプログラムが計算した画面です。ドラッグで見回し、タップで指の反応を試せます。');
  $('maphint').textContent = L('Drag to move, square handles to resize, round handle to turn. Wheel zooms, dragging empty ground moves the map. Delete, D (duplicate), Ctrl+Z.', 'ドラッグで移動、四角で大きさ、丸で向き。ホイールで拡大、何もない所のドラッグで地図を移動。Deleteで削除、Dで複製、Ctrl+Zで戻す。');
  $('template').replaceChildren(el('option', {value: ''}, L('New from…', '新規作成…')), ...['torii', 'lake', 'lanterns', 'village', 'empty'].map(k => el('option', {value: k}, name(k + '_'))));
  const put = o => { const [x, z] = map.centre(); return {x, z, ...o}; }, push = (kind, a, o) => { a.push(o), S.sel = {kind, i: a.length - 1}, S.section = kind === 'feature' ? 'land' : 'things', redo(); };
  const treeKinds = () => { if (!Object.keys(S.doc.trees).length) S.doc.trees.broad = {kind: 'broad'}; return Object.keys(S.doc.trees)[0]; };
  const own = S.doc ? Object.keys(S.doc.models) : [];
  $('addbar').replaceChildren(adder(L('+ land', '＋ 地形'), names(FEATURES), k => push('feature', S.doc.terrain.features, put(k === 'river' ? {kind: k, x: 60, z: 128, x2: 200, z2: 120, r: 4} : k === 'mountains' ? {kind: k, x: 128, z: 128, rx: 75, rz: 75, h: 40} : {kind: k, rx: 20, rz: 16}))),
    adder(L('+ thing', '＋ 物'), names([...own, ...READY]), k => push('item', S.doc.items, put(/boat|floating/.test(k) ? {model: k, move: {drift: [1.5, 0, 1], bob: .04, sway: 8}} : {model: k}))),
    button(L('+ tree', '＋ 木'), () => push('item', S.doc.items, put({tree: treeKinds()}))));
}
$('lang').onchange = () => { lang.now = localStorage.cinemaLang = $('lang').value, labels(), modeler.labels(), refresh(); };
$('undo').onclick = () => step(past, future), $('redo').onclick = () => step(future, past);
document.querySelectorAll('#tabs button').forEach(b => (b.onclick = () => page(b.dataset.page)));
$('template').onchange = async () => { const k = $('template').value; $('template').value = ''; if (k) open(await (await fetch(`templates/${k}.json`)).text(), k + '.json') && labels(); };
$('open').onclick = () => $('file').click();
$('file').onchange = async e => { const f = e.target.files[0]; e.target.value = ''; if (f) open(await f.text(), f.name) && labels(); };
document.ondragover = e => e.preventDefault();
document.ondrop = async e => { e.preventDefault(); const f = [...e.dataTransfer.files]; if (f.some(q => /\.obj$/i.test(q.name))) page('model'), modeler.importObj(f); else if (f[0]) open(await f[0].text(), f[0].name) && labels(); };
$('save').onclick = () => download(S.file.replace(/[^\w.-]/g, '_'), last, 'application/json');
$('board').onclick = () => {
  const f = S.file.replace(/[^\w.-]/g, '_'), h = $('help');
  h.replaceChildren(el('h2', {}, L('Put it on the board', '実機に入れる')),
    el('h3', {}, L('With the project (recommended)', 'プロジェクトを使う（推奨）')), el('p', {}, L(`Save the scene into the folder scenes/ of your project, then:`, `シーンをプロジェクトの scenes/ に保存して、次を実行します。`)), el('pre', {}, `python3 tools/cinema.py -C myproject bake\npython3 tools/cinema.py -C myproject check\npython3 tools/cinema.py -C myproject flash`), button(L('Save ', '保存: ') + f, () => $('save').click(), 'main'),
    el('h3', {}, L('Without installing ESP-IDF', 'ESP-IDFを入れずに')), el('p', {}, L('Download the player firmware from the releases page once, and the baked scene from here. The board must be a Freenove FNK0104B.', '再生用ファームウェアをリリースページから一度だけ、焼いたシーンをここから取得します。ボードは Freenove FNK0104B に限ります。')), el('pre', {}, `pip install esptool\npython3 -m esptool --chip esp32s3 -b 921600 write_flash 0x0 cinema-player.bin 0x200000 assets.bin`),
    el('div', {className: 'row'}, button(L('Download assets.bin', 'assets.binを保存'), async e => { const b = e.target; b.disabled = true, b.textContent = L('computing…', '計算中…'); await whenBaked(); download('assets.bin', assets), b.disabled = false, b.textContent = L('Download assets.bin', 'assets.binを保存'); }), el('a', {href: 'https://github.com/kyoro/cinemaESP32/releases', target: '_blank', rel: 'noopener'}, L('Player firmware', '再生用ファームウェア'))),
    el('p', {className: 'row'}, el('span', {className: 'grow'}), button(L('Close', '閉じる'), () => h.close())));
  h.showModal();
};
document.onkeydown = e => {
  if (/INPUT|TEXTAREA|SELECT/.test(e.target.tagName) && e.target.type !== 'range') return;
  const k = e.key.toLowerCase();
  if ((e.ctrlKey || e.metaKey) && k === 'z') e.preventDefault(), e.shiftKey ? step(future, past) : step(past, future);
  else if ((e.ctrlKey || e.metaKey) && k === 'y') e.preventDefault(), step(future, past);
  else if (e.ctrlKey || e.metaKey || e.altKey) return;
  else if (k === 'delete' || k === 'backspace') S.page === 'model' ? modeler.remove() : remove();
  else if (k === 'd') S.page === 'model' ? modeler.duplicate() : duplicate();
};

export { labels };
S.M = await Cinema();
cost = await (await fetch('cost_model.json')).json();
draft = worker(), final = worker();
modeler.init(), map.init();
let start = localStorage.cinemaScene;
if (!start) start = await (await fetch('templates/torii.json')).text();
try { load(parse(start)); } catch { load(parse(await (await fetch('templates/torii.json')).text())); }
labels(), modeler.labels(), page('scene'), requestAnimationFrame(loop);
window.cinema = S; // for the console and for tests
