// Small helpers: language, elements, input rows.
export const lang = {now: localStorage.cinemaLang || (navigator.language.startsWith('ja') ? 'ja' : 'en')};
export const L = (en, ja) => (lang.now === 'ja' ? ja : en);
export const $ = id => document.getElementById(id);
export const el = (tag, props = {}, ...kids) => {
  const e = document.createElement(tag);
  for (const k in props) k in e && k !== 'list' ? (e[k] = props[k]) : e.setAttribute(k, props[k]);
  e.append(...kids.filter(k => k != null));
  return e;
};
const tidy = v => +(+v).toFixed(4);
export const hex = c => (typeof c === 'string' ? c : '#' + c.map(v => Math.round(Math.min(1, Math.max(0, v)) * 255).toString(16).padStart(2, '0')).join(''));
// Every row edits obj[key] and calls done(). `was` is what counts while the key is absent.
export const num = (label, obj, key, was, min, max, step, done, tip = '') => {
  const v = obj[key] ?? was, r = el('input', {type: 'range', min, max, step, value: v}), n = el('input', {type: 'number', step, value: tidy(v)});
  const set = (x, o) => { if (x === '' || isNaN(x)) return; obj[key] = tidy(x); o.value = x; done(); };
  r.oninput = () => set(r.value, n), n.oninput = () => set(n.value, r);
  r.setAttribute('aria-label', label), n.setAttribute('aria-label', label);
  return el('div', {className: 'f', title: tip}, el('label', {}, label), r, n);
};
export const check = (label, obj, key, was, done) => {
  const c = el('input', {type: 'checkbox', checked: !!(obj[key] ?? was)});
  c.onchange = () => { obj[key] = c.checked; done(); };
  return el('label', {className: 'f two'}, label, c);
};
export const pick = (label, obj, key, was, options, done) => {
  const s = el('select', {}, ...options.map(([v, t]) => el('option', {value: v}, t)));
  s.value = obj[key] ?? was;
  s.onchange = () => { obj[key] = s.value; done(true); };
  return el('label', {className: 'f two'}, label, s);
};
export const text = (label, obj, key, done) => {
  const t = el('input', {type: 'text', value: obj[key] ?? ''});
  t.oninput = () => { obj[key] = t.value; done(); };
  return el('label', {className: 'f two'}, label, t);
};
export const colour = (label, obj, key, was, done, gain = false) => { // gain: values above 1 keep their brightness
  const now = obj[key] ?? was, g = gain && Array.isArray(now) ? Math.max(1, ...now) : 1, c = el('input', {type: 'color', value: hex(Array.isArray(now) ? now.map(v => v / g) : now)});
  c.oninput = () => { const h = c.value; obj[key] = gain ? [1, 3, 5].map(i => tidy(parseInt(h.slice(i, i + 2), 16) / 255 * g)) : h; done(); };
  return el('label', {className: 'f two'}, label, c);
};
export const xyz = (label, obj, key, was, step, done, names = 'xyz') => {
  const v = [...(obj[key] ?? was)];
  return el('div', {className: 'f xyz'}, el('span', {}, label), ...[0, 1, 2].map(i => {
    const n = el('input', {type: 'number', step, value: tidy(v[i]), title: names[i]});
    n.setAttribute('aria-label', label + ' ' + names[i]);
    n.oninput = () => { if (n.value === '') return; v[i] = tidy(n.value), obj[key] = [...v], done(); };
    return n;
  }));
};
export const button = (label, f, cls = '') => { const b = el('button', {type: 'button', className: cls}, label); b.onclick = f; return b; };
export const group = (title, sel, ...kids) => el('fieldset', {className: sel ? 'sel' : ''}, el('legend', {}, title), ...kids);
export const download = (name, data, type = 'application/octet-stream') => {
  const a = el('a', {href: URL.createObjectURL(new Blob([data], {type})), download: name});
  a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 5000);
};
// JSON with // comments and trailing commas, as the baker accepts it
export const parse = s => JSON.parse(s.replace(/"(?:\\.|[^"\\])*"|\/\/[^\n]*|,(?=\s*[}\]])/g, m => (m[0] === '"' ? m : '')));
export const print = d => JSON.stringify(d, null, 2).replace(/\[\s+([^[\]{}]*?)\s+\]/g, (m, a) => '[' + a.replace(/\s*\n\s*/g, ' ') + ']').replace(/\{\n\s+([^{}]{1,110}?)\n\s+\}/g, (m, a) => '{' + a.replace(/\n\s*/g, ' ') + '}') + '\n';
