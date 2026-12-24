// SPDX-License-Identifier: MPL-2.0
// Subtract 101 from a computer, live over USB: the installer page's Controls tab, laid out 1-to-1 with the FM-1.
//   - Always in view: PRESETS (OSC1 WAVE), ALGORITHM (OSC2 WAVE) and Home's KNOB 1-4, as on the FM-1's Home page.
//   - The FM-1's Home picture of the synth; each block opens the pages its button opens (the button is named under it).
//   - One editor: that button's pages, with KNOB 1-4 where the FM-1 has them, each with the FM-1's own explanation.
//   - "All controls": every control the FM-1 reports, in one list (any this page doesn't know, at the end).
// layout.json is made from the firmware's source (tools/make_layout.py), controls.json from the firmware itself
// (tools/make_controls.mjs): the words and places are the FM-1's, and the tests fail if they drift.
// Nothing is kept on the FM-1 until Save. Undo, and Reset to the saved value, are this page's; A/B Compare is the
// FM-1's own (SEL + FX), so what it plays is exactly what the FM-1 compares.
// On the emulator page (tools/make_emulator.py) the same panel works the emulated FM-1: the page gives window.S1_EMU,
// whose link carries the same messages to the firmware in the browser instead of over USB; the emulator's own knobs
// and buttons still work, and the panel follows them as it follows a real FM-1's.
import { S1, LIST, GROUPS } from './s1.js';
import { askAll } from '../../base/web/fm1ports.js';

const SNAP = /*SNAP*/null;                                     // controls.json
const LAY = /*LAYOUT*/null;                                    // layout.json
const $ = (tag, props = {}, ...kids) => {
  const e = document.createElement(tag);
  for (const [k, v] of Object.entries(props)) {
    if (v === undefined || v === null || v === false) continue;
    if (k in e && !/^(aria-|data-|role$)/.test(k)) e[k] = v; else e.setAttribute(k, v === true ? '' : v);
  }
  e.append(...kids.filter(k => k !== null && k !== undefined && k !== false && k !== ''));
  return e;
};
const NS = 'http://www.w3.org/2000/svg';
const svg = (tag, attrs = {}, ...kids) => { const e = document.createElementNS(NS, tag); for (const [k, v] of Object.entries(attrs)) e.setAttribute(k, v); e.append(...kids); return e; };
const root = document.getElementById('s1');
const EMU = window.S1_EMU || null;                            // (the emulator page: its FM-1, not one over USB)
const WHO = EMU ? 'the emulator' : 'the FM-1';
const KNOB = ['KNOB 1', 'KNOB 2', 'KNOB 3', 'KNOB 4'];
const pause = ms => new Promise(r => setTimeout(r, ms));
const said = s => s.toLowerCase().replace(/\b(osc|lfo)(\d?)\b/g, (m, a, n) => a.toUpperCase() + (n ? ' ' + n : ''));   // (for screen readers)

let s1 = null, link = null, access = null, live = false, spec = SNAP.controls, values = SNAP.values.slice(), names = SNAP.names;
let byKey = new Map(spec.map(c => [c.key, c])), texts = SNAP.texts, saved = SNAP.values.slice();
let timer = 0, seen = -1, busy = false, dragging = null, view = 'one', sel = 1, fmPage = -1, st = null;
const prefs = { explain: true, follow: true };
try { Object.assign(prefs, JSON.parse(localStorage.getItem('s1-prefs') || '{}')); } catch (_) { /* (no storage here) */ }
const cells = [];                                              // {c, f, own}: what shows each control, by part of the page
let owner = 'main';
const waiting = new Map();                                     // control -> newest value, until sent
const undo = [];                                               // steps: Map(control -> [from, to])
let group = null, groupTimer = 0;
const ui = {};

const say = (t, bad) => { ui.status.textContent = t; ui.status.classList.toggle('bad', !!bad); };
const reads = (c, v) => c.choices ? c.choices[v - c.lo] ?? String(v) : texts[c.key] ? texts[c.key][v - c.lo] ?? String(v) : String(v);
const about = key => (prefs.explain && LAY.explain[key]) || '';
const ctl = key => byKey.get(key);
const now = c => values[c.i];
const nice = s => (s.charAt(0) + s.slice(1).toLowerCase()).replace(/\blfo\b/i, 'LFO');

/* ---- sending: one message under way at a time, each control's newest value in the next ---- */
function put(c, v, how = 'edit') {
  v = Math.min(c.hi, Math.max(c.lo, Math.round(v)));
  const from = values[c.i];
  if (v === from) return;
  if (how === 'edit') remember(c, from, v);
  values[c.i] = v; paint(c); quiet();
  if (live) { waiting.set(c, v); pump(); }
}
async function pump() {
  if (busy || !live) return;
  busy = true;
  try {
    while (waiting.size) {
      const list = [...waiting.entries()];
      waiting.clear();
      const got = await s1.set(list);
      list.forEach(([c], n) => {
        if (!waiting.has(c)) {
          if (got[n] !== values[c.i] && c.scope === 0) say(`${c.label} is locked in this lesson step.`);
          values[c.i] = got[n]; if (dragging !== c) paint(c);
        }
      });
    }
  } catch (e) { lost(e); }
  busy = false;
}
const paint = c => cells.forEach(x => { if (x.c === c) x.f(values[c.i]); });
const show = (c, f) => { cells.push({ c, f, own: owner }); f(values[c.i]); };

/* ---- undo: one drag, or one run of key presses, is one step ---- */
function remember(c, from, to) {
  if (!group) { group = new Map(); undo.push(group); if (undo.length > 200) undo.shift(); }
  if (!group.has(c)) group.set(c, [from, to]); else group.get(c)[1] = to;
  clearTimeout(groupTimer);
  if (!dragging) groupTimer = setTimeout(() => { group = null; }, 700);
  ui.undo.disabled = !live || !undo.length;
}
function endGroup() { dragging = null; clearTimeout(groupTimer); group = null; }
function undoOne() {
  const g = undo.pop();
  group = null;
  if (g) {
    for (const [c, [from]] of g) put(c, from, 'undo');
    say(`Undone: ${[...g.keys()].map(c => c.label).join(', ')}.`);
  }
  ui.undo.disabled = !live || !undo.length;
}
/* back to the value in the sound last loaded or saved (a rhythm setting, which no sound keeps: its starting value) */
function reset(c) {
  endGroup();
  put(c, c.scope === 0 ? saved[c.i] : c.detent);
  endGroup();
  say(`${c.label} back to ${reads(c, now(c))}.`);
}
function forget(note) { undo.length = 0; group = null; if (ui.undo) ui.undo.disabled = true; if (note) say(note); }

/* ---- a change nobody can hear, as the FM-1 says it: "OSC2 SILENT: RAISE MIX" (app.c osc2_silent) ---- */
function silent(c) {
  const mix = ctl('osc.mix'), mode = ctl('osc.mode');
  if (!mix || !mode || now(mix) || mode.choices[now(mode) - mode.lo] === 'X-FM') return false;
  return ['osc.detune', 'osc.semitone', 'osc.wave2'].includes(c.key) || (c.key === 'osc.mod_depth' && mode.choices[now(mode) - mode.lo] === 'SYNC');
}
function quiet() {
  root.querySelectorAll('.s1-c[data-key]').forEach(e => {
    const c = ctl(e.dataset.key), why = c && silent(c) ? 'OSC2 SILENT: RAISE MIX' : '';
    e.classList.toggle('s1-idle', !!why);
    const n = e.querySelector('.s1-why'); if (n && n.textContent !== why) { n.textContent = why; n.title = why && 'OSC MIX is 0, so OSC 2 is not heard and this changes nothing you can hear. The FM-1 says the same.'; }
  });
  drawWires();
}

/* ---- one control, with its place on the FM-1, its value in the FM-1's words, and the FM-1's explanation ---- */
function frame(c, where, body, compact) {
  const id = `s1-${owner}-${c.i}`, ex = about(c.key), exId = ex ? id + '-ex' : undefined;
  const out = $('output', { htmlFor: id, className: 's1-val' });
  const box = $('div', { className: `s1-c${compact ? ' s1-compact' : ''}`, 'data-key': c.key },
    $('div', { className: 's1-head' },
      $('label', { htmlFor: id, 'aria-label': `${where ? where + ', ' : ''}${said(c.label)}` }, where ? $('span', { className: 's1-knob' }, where) : null, $('span', { className: 's1-name' }, c.label)),
      $('span', { className: 's1-vr' }, out,
      $('button', { type: 'button', className: 's1-reset', title: 'Back to the value in the sound last loaded or saved (or double-click the control)', 'aria-label': `${said(c.label)}: back to the saved value`, onclick: () => reset(c) }, '↺'))),
    body(id, exId),
    $('p', { className: 's1-why', 'aria-live': 'polite' }),
    ex ? $('p', { className: 's1-ex', id: exId }, ex) : null);
  show(c, v => { out.textContent = reads(c, v); });
  return box;
}
function control(c, where = '', compact = false) {
  if (c.choices && c.choices.length <= 5) {                    // a few choices: buttons, one per choice
    return frame(c, where, (id, ex) => {
      const g = $('div', { className: 's1-seg', role: 'radiogroup', id, 'aria-label': said(c.label), 'aria-describedby': ex });
      const bs = c.choices.map((t, n) => $('button', { type: 'button', role: 'radio', onclick: () => { endGroup(); put(c, c.lo + n); endGroup(); }, ondblclick: () => reset(c) }, t));
      g.onkeydown = e => {
        const d = { ArrowRight: 1, ArrowDown: 1, ArrowLeft: -1, ArrowUp: -1 }[e.key];
        if (d) { e.preventDefault(); endGroup(); put(c, now(c) + d); endGroup(); bs[now(c) - c.lo].focus(); }
      };
      g.append(...bs);
      show(c, v => bs.forEach((b, n) => { const on = c.lo + n === v; b.setAttribute('aria-checked', on); b.tabIndex = on ? 0 : -1; }));
      return g;
    }, compact);
  }
  if (c.choices) {                                             // more: a menu
    return frame(c, where, (id, ex) => {
      const s = $('select', { id, 'aria-describedby': ex, ondblclick: () => reset(c) }, ...c.choices.map((t, n) => $('option', { value: c.lo + n }, t)));
      s.onchange = () => { endGroup(); put(c, +s.value); endGroup(); };
      show(c, v => { s.value = v; });
      return s;
    }, compact);
  }
  return frame(c, where, (id, ex) => {                         // a value: a slider, in the FM-1's units
    const r = $('input', { type: 'range', id, min: c.lo, max: c.hi, step: 1, 'aria-describedby': ex });
    r.addEventListener('pointerdown', () => { endGroup(); dragging = c; });
    r.addEventListener('pointerup', endGroup);
    r.addEventListener('pointercancel', endGroup);
    r.oninput = () => put(c, +r.value);
    r.ondblclick = () => reset(c);
    show(c, v => {
      if (dragging !== c) r.value = v;
      r.setAttribute('aria-valuetext', reads(c, v));
      r.style.setProperty('--at', `${((v - c.lo) * 100) / (c.hi - c.lo || 1)}%`);
    });
    return r;
  }, compact);
}
function slot(key, where, compact) {                           // a knob's place on a page, as the FM-1 has it
  if (key === null) return $('div', { className: 's1-c s1-empty' }, $('div', { className: 's1-head' }, $('span', { className: 's1-knob' }, where), $('span', { className: 's1-dim' }, 'nothing on this knob here')));
  if (ctl(key)) return control(ctl(key), where, compact);
  return $('div', { className: 's1-c s1-off', 'data-off': key },      // (on the FM-1 only: Retrigger is a setting kept in the FM-1, not in the sound)
    $('div', { className: 's1-head' }, $('span', {}, $('span', { className: 's1-knob' }, where), $('span', { className: 's1-name' }, LAY.not_on_usb[key] || key))),
    $('p', { className: 's1-why' }, 'Turn it on the FM-1 itself: this setting can’t be reached over USB.'),
    about(key) ? $('p', { className: 's1-ex' }, about(key)) : null);
}

/* ---- an envelope, drawn and dragged: ATTACK, DECAY, SUSTAIN, RELEASE are KNOB 1-4 ---- */
function envelope(keys, name) {
  const [A, D, S, R] = keys.map(ctl), W = 400, H = 100, P = 14, seg = (W - 2 * P) / 4.3;
  if (![A, D, S, R].every(Boolean)) return null;
  const box = svg('svg', { viewBox: `0 0 ${W} ${H}`, class: 's1-draw', role: 'group', 'aria-label': `${name}, drawn: drag a point, or use the knobs under it.` });
  const fill = svg('path', { class: 's1-fill' }), line = svg('path', { class: 's1-line' });
  const point = lbl => { const g = svg('g', { class: 's1-pt', tabindex: 0, role: 'slider', 'aria-label': lbl }); g.append(svg('circle', { r: 22, class: 's1-hit' }), svg('circle', { r: 8 })); return g; };
  const pa = point(`${name}: Attack, KNOB 1. Left and right arrows.`);
  const pd = point(`${name}: Decay, KNOB 2, with left and right; Sustain, KNOB 3, with up and down.`);
  const pr = point(`${name}: Release, KNOB 4. Left and right arrows.`);
  const tag = (x, t) => svg('text', { x, y: H - 1, class: 's1-tag', 'text-anchor': 'middle' }, t);
  const tags = [tag(0, 'A'), tag(0, 'D'), tag(0, 'S'), tag(0, 'R')];
  box.append(svg('line', { x1: P, y1: H - 20, x2: W - P, y2: H - 20, class: 's1-axis' }), fill, line, ...tags, pa, pd, pr);
  const base = H - 20, top = 12;
  const at = () => { const a = P + (now(A) / 127) * seg, d = a + (now(D) / 127) * seg, h = d + seg * 1.15, r = h + (now(R) / 127) * seg; return { a, d, h, r, y: base - (now(S) / 127) * (base - top) }; };
  const draw = () => {
    const p = at(), path = `M${P},${base} L${p.a},${top} L${p.d},${p.y} L${p.h},${p.y} L${p.r},${base}`;
    line.setAttribute('d', path); fill.setAttribute('d', path + ' Z');
    pa.setAttribute('transform', `translate(${p.a},${top})`); pd.setAttribute('transform', `translate(${p.d},${p.y})`); pr.setAttribute('transform', `translate(${p.r},${base})`);
    [[P, p.a], [p.a, p.d], [p.d, p.h], [p.h, p.r]].forEach(([x0, x1], n) => { tags[n].setAttribute('x', (x0 + x1) / 2); tags[n].style.visibility = x1 - x0 < 12 ? 'hidden' : ''; });
    pa.setAttribute('aria-valuetext', `Attack ${reads(A, now(A))}`);
    pd.setAttribute('aria-valuetext', `Decay ${reads(D, now(D))}, Sustain ${reads(S, now(S))}`);
    pr.setAttribute('aria-valuetext', `Release ${reads(R, now(R))}`);
  };
  [A, D, S, R].forEach(c => show(c, draw));
  const k = dx => (dx * 127) / seg;
  drag(box, pa, A, q => put(A, k(q.x - P)));
  drag(box, pd, D, q => { put(D, k(q.x - at().a)); put(S, ((base - q.y) / (base - top)) * 127); });
  drag(box, pr, R, q => put(R, k(q.x - at().h)));
  arrows(pa, A, null); arrows(pd, D, S); arrows(pr, R, null);
  [pa, pd, pr].forEach(g => g.addEventListener('dblclick', () => [A, D, S, R].forEach(reset)));
  return $('figure', { className: 's1-fig' }, box, $('figcaption', {}, `${name}, drawn from its four knobs. Drag a point, or focus it and use the arrow keys (Shift: bigger steps).`));
}
function drag(box, handle, c, on) {                            // a point dragged: one Undo step
  handle.addEventListener('pointerdown', e => {
    if (!live) return;
    e.preventDefault(); handle.setPointerCapture(e.pointerId); endGroup(); dragging = c;
    const move = ev => on(new DOMPoint(ev.clientX, ev.clientY).matrixTransform(box.getScreenCTM().inverse()));
    const up = () => { handle.removeEventListener('pointermove', move); handle.removeEventListener('pointerup', up); handle.removeEventListener('pointercancel', up); endGroup(); };
    handle.addEventListener('pointermove', move); handle.addEventListener('pointerup', up); handle.addEventListener('pointercancel', up);
  });
}
function arrows(g, lr, ud) {                                   // (arrows: 1 step; with Shift, 8)
  g.addEventListener('keydown', e => {
    if (!live) return;
    const n = e.shiftKey ? 8 : 1, d = { ArrowRight: [lr, n], ArrowLeft: [lr, -n], ArrowUp: [ud, n], ArrowDown: [ud, -n] }[e.key];
    if (d && d[0]) { e.preventDefault(); put(d[0], now(d[0]) + d[1]); }
  });
  g.addEventListener('keyup', e => { if (/^Arrow/.test(e.key)) groupTimer = setTimeout(() => { group = null; }, 700); });
}

/* ---- the filter, drawn: an illustration, not a measurement. Its point is Home's KNOB 3 (cutoff) and 4 (resonance) ---- */
function filterCurve() {
  const cut = ctl('filter.cutoff'), res = ctl('filter.resonance'), type = ctl('filter.type'), W = 400, H = 100, P = 14;
  if (!cut || !res || !type) return null;
  const box = svg('svg', { viewBox: `0 0 ${W} ${H}`, class: 's1-draw', role: 'group', 'aria-label': 'The filter, drawn as an illustration.' });
  const line = svg('path', { class: 's1-line' }), fill = svg('path', { class: 's1-fill' });
  const dot = svg('g', { class: 's1-pt', tabindex: 0, role: 'slider', 'aria-label': 'Cutoff, Home KNOB 3, with left and right; Resonance, Home KNOB 4, with up and down.' });
  dot.append(svg('circle', { r: 22, class: 's1-hit' }), svg('circle', { r: 8 }));
  box.append(svg('line', { x1: P, y1: H - P, x2: W - P, y2: H - P, class: 's1-axis' }),
    svg('text', { x: P, y: H - 1, class: 's1-tag' }, 'low'), svg('text', { x: W - P, y: H - 1, class: 's1-tag', 'text-anchor': 'end' }, 'high'), fill, line, dot);
  const flat = 42, peak = 28, floor = H - P;
  const draw = () => {
    const fc = P + (now(cut) / 127) * (W - 2 * P), q = now(res) / 127, t = type.choices[now(type) - type.lo] || '', steep = /12/.test(t) ? 0.55 : 1, pts = [];
    for (let x = P; x <= W - P; x += 4) {
      const o = (x - fc) / 60, bump = q * peak * Math.exp(-o * o * 5);
      const fall = /HPF/.test(t) ? Math.max(0, -o) : /BPF/.test(t) ? Math.abs(o) * 0.8 : Math.max(0, o);
      pts.push(`${x},${Math.min(floor, flat + fall * 34 * steep - bump).toFixed(1)}`);
    }
    line.setAttribute('d', 'M' + pts.join(' L'));
    fill.setAttribute('d', `M${P},${floor} L${pts.join(' L')} L${W - P},${floor} Z`);
    dot.setAttribute('transform', `translate(${fc},${flat - q * peak})`);
    dot.setAttribute('aria-valuetext', `Cutoff ${reads(cut, now(cut))}, Resonance ${reads(res, now(res))}, ${t}`);
  };
  [cut, res, type].forEach(c => show(c, draw));
  drag(box, dot, cut, p => { put(cut, ((p.x - P) / (W - 2 * P)) * 127); put(res, ((flat - p.y) / peak) * 127); });
  arrows(dot, cut, res);
  dot.addEventListener('dblclick', () => { reset(cut); reset(res); });
  return $('figure', { className: 's1-fig' }, box,
    $('figcaption', {}, 'An illustration, not a measurement. Drag the point: sideways is CUTOFF, up is RESONANCE (Home KNOB 3 and 4).'));
}

/* ---- the picture: the FM-1's Home screen (app.c chain_draw), each block opening what its button opens ---- */
const BLOCKS = [   // [name, page, x, y, w, h, the button under it on the FM-1]
  ['OSC 1', 1, 6, 8, 74, 32, ''], ['OSC 2', 1, 6, 50, 74, 32, 'EDIT'],
  ['FILTER', 2, 120, 29, 86, 34, 'ENV 1, 2'], ['AMP', 4, 224, 29, 64, 34, 'ENV 3'], ['FX', 6, 306, 29, 70, 34, 'FX'],
  ['LFO', 5, 120, 96, 86, 26, 'LFO'], ['VOICE', 8, 224, 96, 64, 26, 'SEQ'], ['RHYTHM', 9, 306, 96, 70, 26, 'ARP'],
];
function picture() {
  const box = svg('svg', { viewBox: '0 0 420 138', class: 's1-pic', role: 'group',
    'aria-label': `${LAY.pages[0].about} Choose a part to edit it here.` });
  ui.wires = svg('g', { class: 's1-wires', 'aria-hidden': 'true' });
  ui.blocks = [];
  box.append(ui.wires);
  for (const [name, page, x, y, w, h, btn] of BLOCKS) {
    const p = LAY.pages[page];
    const g = svg('g', { class: 's1-blk', tabindex: 0, role: 'button', 'data-page': page,
      'aria-label': `${name}${btn ? `, the ${btn} button` : ''}: ${nice(p.name)}${p.nn > 1 ? ` and the other ${p.button} pages` : ''}` });
    const hw = Math.max(w, 36), hh = Math.max(h, 36);          // (at least 44px to touch on a computer's screen)
    g.append(svg('rect', { x: x + (w - hw) / 2, y: y + (h - hh) / 2, width: hw, height: hh, class: 's1-hit' }), svg('rect', { x, y, width: w, height: h, rx: 6, class: 's1-box' }), svg('text', { x: x + w / 2, y: y + h / 2 + 5, 'text-anchor': 'middle', class: 's1-bname' }, name));
    if (btn) g.append(svg('text', { x: x + w / 2, y: y + h + 13, 'text-anchor': 'middle', class: 's1-btn' }, btn));
    g.addEventListener('click', () => select(page));
    g.addEventListener('keydown', e => {
      if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); select(page); }
      const d = { ArrowRight: 1, ArrowDown: 1, ArrowLeft: -1, ArrowUp: -1 }[e.key];
      if (d) { e.preventDefault(); const n = ui.blocks.indexOf(g); ui.blocks[(n + d + ui.blocks.length) % ui.blocks.length].focus(); }
    });
    box.append(g); ui.blocks.push(g);
  }
  box.append(svg('text', { x: 392, y: 51, class: 's1-btn' }, 'OUT'));
  drawWires();
  return box;
}
function partsList() {                                         // (a phone: the picture is too small to touch, so the same parts as buttons)
  const parts = [['OSC 1+2', 1, 'EDIT'], ...BLOCKS.slice(2).map(([name, page, , , , , btn]) => [name, page, btn])];
  ui.parts = $('div', { className: 's1-parts', role: 'group', 'aria-label': 'Open a part (under each, its FM-1 button)' }, ...parts.map(([name, page, btn]) =>
    $('button', { type: 'button', className: 'plain', 'data-page': page, onclick: () => select(page) }, name, btn !== name ? $('small', {}, btn) : null)));
  const small = matchMedia('(max-width: 640px)'), fit = () => {
    ui.blocks.forEach(g => { g.setAttribute('tabindex', small.matches ? -1 : 0); small.matches ? g.setAttribute('aria-hidden', 'true') : g.removeAttribute('aria-hidden'); });
  };
  small.addEventListener('change', fit); fit();
  return ui.parts;
}
function drawWires() {
  if (!ui.wires) return;
  const W = ui.wires, v = k => (ctl(k) ? now(ctl(k)) : 0);
  W.replaceChildren();
  const wire = (d, cls = '') => W.append(svg('path', { d, class: `s1-wire ${cls}` }));
  const mode = ctl('osc.mode'), xfm = mode && mode.choices[now(mode) - mode.lo] === 'X-FM';
  wire('M80,24 L97,42'); wire('M80,66 L97,50', v('osc.mix') || xfm ? '' : 'off');     // (OSC 2 heard only through the mix, or X-FM)
  W.append(svg('circle', { cx: 104, cy: 46, r: 8, class: 's1-mix' }), svg('text', { x: 104, y: 50, 'text-anchor': 'middle', class: 's1-btn' }, '+'));
  wire('M112,46 L120,46'); wire('M206,46 L224,46'); wire('M288,46 L306,46'); wire('M376,46 L388,46');
  if (v('lfo.depth')) {                                        // the LFO's dashed line, drawn only when its depth is up
    const dest = ctl('lfo.destination'), to = dest ? dest.choices[now(dest) - dest.lo] : '';
    wire(to === 'CUTOFF' ? 'M163,96 L163,63' : 'M120,109 L43,109 L43,82', 'mod');
  }
  const grp = LAY.pages[sel].button;
  ui.blocks.forEach(g => {
    const p = +g.dataset.page, on = grp === 'ENV' ? (p === 2 ? sel <= 3 : p === 4 && sel === 4) : LAY.pages[p].button === grp;
    g.classList.toggle('sel', on); g.setAttribute('aria-pressed', on);
    ui.parts?.querySelector(`[data-page="${p}"]`)?.setAttribute('aria-pressed', on);
  });
}

/* ---- the editor: the selected button's pages, KNOB 1-4 as on the FM-1 ---- */
function select(page, from) {
  if (LAY.pages[page].button === 'ARP') {                      // (on the FM-1 the generator page shown is the one PLAY runs)
    const g = ctl('gen.generator');
    if (g && from !== 'fm1' && live && page - 9 !== now(g)) { endGroup(); put(g, page - 9); endGroup(); }
  }
  sel = page; editor(); drawWires();
  if (from !== 'fm1') ui.editor.querySelector('h2')?.focus({ preventScroll: true });
}
function editor() {
  for (let n = cells.length - 1; n >= 0; n--) if (cells[n].own === 'ed') cells.splice(n, 1);
  owner = 'ed';
  const p = LAY.pages[sel], tabs = LAY.pages.map((q, i) => [q, i]).filter(([q]) => q.button === p.button);
  const pic = /ENVELOPE$/.test(p.name) ? envelope(p.knobs, nice(p.name)) : p.name === 'FILTER' ? filterCurve() : null;
  ui.editor.replaceChildren(...[
    $('div', { className: 's1-ed-top' },
      $('h2', { tabIndex: -1 }, nice(p.name), $('span', { className: 's1-dim' }, ` · the ${p.button} button${p.nn > 1 ? `, page ${p.of} of ${p.nn}` : ''}`)),
      tabs.length > 1 ? $('div', { className: 's1-tabs', role: 'group', 'aria-label': `The ${p.button} button’s pages` }, ...tabs.map(([q, i]) =>
        $('button', { type: 'button', className: 'plain', 'aria-pressed': i === sel, onclick: () => select(i) }, `${q.of}/${q.nn} ${nice(q.name)}`))) : null),
    prefs.explain ? $('p', { className: 's1-about' }, p.about) : null,
    p.button === 'ARP' ? $('p', { className: 's1-dim s1-small' }, 'As on the FM-1, the page shown here is the generator that PLAY runs.') : null,
    $('div', { className: 's1-knobs' }, ...p.knobs.map((k, n) => slot(k, KNOB[n])))].filter(Boolean));
  ui.draw.replaceChildren(...(pic ? [pic] : []));
  ui.draw.hidden = !pic;
  owner = 'main';
  quiet(); lock();
}

/* ---- the page ---- */
function shell() {
  ui.status = $('p', { id: 's1-status', role: 'status', 'aria-live': 'polite' });
  ui.connect = $('button', { type: 'button', onclick: connect }, 'Connect');
  ui.slot = $('select', { id: 's1-slot' });
  ui.slot.onchange = () => act(async () => { await s1.load(+ui.slot.value); await s1.read(); values = s1.values.slice(); saved = values.slice(); repaint(); forget(); }, `Loaded ${names[+ui.slot.value]}.`);
  ui.play = $('button', { type: 'button', className: 'plain', 'aria-pressed': 'false', title: 'PLAY on the FM-1: starts or stops the rhythm generator', onclick: () => act(() => tap('PLAY')) }, '▶ Play');
  ui.undo = $('button', { type: 'button', className: 'plain', disabled: true, title: 'Undo the last change made on this page (Ctrl+Z)', onclick: undoOne }, '↶ Undo');
  ui.compare = $('button', { type: 'button', className: 'plain', 'aria-pressed': 'false', title: 'SEL + FX on the FM-1: A is the sound as saved, B is yours. Your edits are kept.', onclick: () => act(() => tap('FX', 'SEL')) }, 'A/B Compare');
  ui.saveTo = $('select', { 'aria-label': 'Save to user slot' });
  ui.saveName = $('input', { type: 'text', maxLength: 11, placeholder: 'NAME', 'aria-label': 'Name to save under (up to 11 letters)', autocapitalize: 'characters' });
  ui.saveGo = $('button', { type: 'button', onclick: save }, 'Save to this slot');
  ui.saveMenu = $('details', { className: 's1-pop' }, $('summary', {}, 'Save'),
    $('div', { className: 's1-popbody' }, $('label', {}, 'Slot ', ui.saveTo), $('label', {}, 'Name ', ui.saveName), ui.saveGo));
  ui.panic = $('button', { type: 'button', className: 'plain', onclick: () => act(() => s1.panic(), 'All notes off.') }, 'All notes off');
  ui.views = $('div', { className: 's1-seg s1-views', role: 'radiogroup', 'aria-label': 'View' },
    ...[['one', 'One screen'], ['all', 'All controls']].map(([v, t]) => $('button', { type: 'button', role: 'radio', 'data-v': v, onclick: () => { view = v; layout(); } }, t)));
  ui.views.onkeydown = e => { if (/^Arrow/.test(e.key)) { e.preventDefault(); view = view === 'one' ? 'all' : 'one'; layout(); ui.views.querySelector('[aria-checked="true"]').focus(); } };
  ui.screen = $('p', { className: 's1-screen' });
  const pref = (k, t) => $('label', { className: 's1-check' }, $('input', { type: 'checkbox', checked: prefs[k], onchange: e => { prefs[k] = e.target.checked; try { localStorage.setItem('s1-prefs', JSON.stringify(prefs)); } catch (_) { /* */ } build(); } }), ' ', t);
  ui.read = $('button', { type: 'button', className: 'plain', onclick: readScreen }, 'Read the FM-1’s screen');
  ui.gear = $('details', { className: 's1-pop s1-gear' }, $('summary', { 'aria-label': 'Settings' }, '⚙', $('span', { className: 's1-gearword' }, ' Settings')),
    $('div', { className: 's1-popbody' }, pref('explain', 'Show what each control does (the FM-1’s own words)'), pref('follow', 'Open the page the FM-1 is showing'), ui.read, ui.screen));
  ui.where = $('p', { className: 's1-where', 'aria-live': 'off' });
  ui.main = $('section', { className: 's1-main', 'aria-label': 'Always here, as on the FM-1’s Home page: PRESETS, ALGORITHM and KNOB 1 to 4' });
  ui.editor = $('section', { className: 's1-editor', 'aria-label': 'Editor' });
  ui.draw = $('div', { className: 's1-drawwrap' });            // (an envelope or the filter, drawn, for the part being edited)
  ui.stage = $('div', { className: 's1-stage' }, $('div', { className: 's1-picwrap' }, $('section', { 'aria-label': 'The synth, as the FM-1’s Home page draws it' }, picture(),
    $('p', { className: 's1-dim s1-small' }, 'Sound flows left to right. Under each block, its FM-1 button. Dashed: the LFO, when its depth is up.'), partsList()), ui.draw), ui.editor);
  ui.all = $('div', { className: 's1-all' });
  root.append(
    $('div', { className: 's1-bar' },
      $('div', { className: 's1-link' }, ui.connect, $('div', { className: 's1-said' }, ui.status, ui.where)),
      $('div', { className: 's1-tools' }, $('label', { htmlFor: 's1-slot', className: 's1-dim' }, 'Sound'), ui.slot, ui.play, ui.undo, ui.compare, ui.saveMenu, ui.panic, ui.views, ui.gear)),
    ui.main, ui.stage, ui.all);
}
function slots() {
  ui.slot.replaceChildren(...names.map((n, i) => $('option', { value: i }, n)));
  ui.saveTo.replaceChildren(...names.slice(SNAP.factory).map((n, i) => $('option', { value: i }, n)));
  if (st) ui.slot.value = st.slot;
}
function build() {
  cells.length = 0;
  owner = 'main';
  const home = LAY.pages[0];
  const mains = [...LAY.always.map(k => [k, LAY.always_knobs[k]]), ...home.knobs.map((k, n) => [k, KNOB[n]])];
  ui.main.replaceChildren(...mains.map(([k, where]) => slot(k, where, true)));
  editor();
  owner = 'all';                                               // every control the FM-1 reports, by part; unknown ones at the end
  const used = new Set();
  const secs = GROUPS.map(([title, re]) => {
    const cs = spec.filter(c => re.test(c.key) && !used.has(c) && c.key !== 'filter.mode' && c.key !== 'filter.slope');
    cs.forEach(c => used.add(c));
    return cs.length ? $('section', { className: 's1-sec' }, $('h2', {}, title), $('div', { className: 's1-grid' }, ...cs.map(c => control(c)))) : null;
  });
  const more = spec.filter(c => !used.has(c) && c.key !== 'filter.mode' && c.key !== 'filter.slope');
  if (more.length) secs.push($('section', { className: 's1-sec' }, $('h2', {}, 'More'), $('div', { className: 's1-grid' }, ...more.map(c => control(c)))));
  ui.all.replaceChildren($('p', { className: 's1-dim' }, 'Every control the FM-1 reports, by part. (FILTER and SLOPE are left out here: FILTER’s four types hold both.)'), ...secs);
  owner = 'main';
  slots(); layout(); quiet(); lock();
}
const repaint = () => { spec.forEach(paint); quiet(); };
function layout() {
  ui.views.querySelectorAll('button').forEach(b => { const on = b.dataset.v === view; b.setAttribute('aria-checked', on); b.tabIndex = on ? 0 : -1; });
  ui.main.hidden = ui.stage.hidden = view !== 'one';
  ui.all.hidden = view !== 'all';
}
function lock() {
  root.querySelectorAll('.s1-c input, .s1-c select, .s1-c button, .s1-pt').forEach(e => { if ('disabled' in e) e.disabled = !live; else e.setAttribute('aria-disabled', !live); });
  [ui.slot, ui.play, ui.compare, ui.saveTo, ui.saveName, ui.saveGo, ui.panic, ui.read].forEach(e => { e.disabled = !live; });
  ui.undo.disabled = !live || !undo.length;
  root.classList.toggle('s1-offline', !live);
}

async function tap(b, held) {                                  // a button pressed as on the panel (with SEL held, if asked)
  if (held) { await s1.button(held, 1); await pause(30); }
  await s1.button(b, 1); await pause(80); await s1.button(b, 0);
  if (held) { await pause(30); await s1.button(held, 0); }
  await pause(120);
}
async function act(f, note) {
  if (!live) return;
  try { await f(); if (note) say(note); seen = -1; follow(); } catch (e) { s1.lost ? lost(e) : say(e.message, true); }
}
async function save() {
  const i = +ui.saveTo.value, name = ui.saveName.value.trim();
  if (!confirm(`Save the sound as ${names[SNAP.factory + i].slice(0, 3)}${name ? ' ' + name.toUpperCase() : ''}, over what is there now?`)) return;
  await act(() => s1.save(i, name), 'Saved.');
  saved = values.slice(); forget(); ui.saveMenu.open = false;
  try { names = await s1.names(); slots(); } catch (e) { lost(e); }
}
async function readScreen() { if (live) try { ui.screen.textContent = await s1.screen(); } catch (e) { lost(e); } }

/* ---- following the FM-1: what it shows, the sound it has, and any knob turned on its panel ---- */
async function follow() {
  clearTimeout(timer);
  if (!live) return;
  if (!document.hidden && !root.hidden) {
    try {
      const was = st;
      st = await s1.state();
      ui.slot.value = st.slot;
      ui.compare.setAttribute('aria-pressed', st.comparing);
      ui.compare.textContent = st.comparing ? 'A/B: hearing A' : 'A/B Compare';
      ui.play.setAttribute('aria-pressed', st.playing);
      ui.play.textContent = st.playing ? '■ Stop' : '▶ Play';
      ui.where.textContent = [names[st.slot], st.edited && 'EDITED', st.comparing && 'comparing: you hear A, the sound as saved; Compare again for yours',
        st.lesson && `in a lesson, chapter ${st.lesson.chapter}, step ${st.lesson.step + 1}`, LAY.pages[st.page] && `${WHO} shows ${nice(LAY.pages[st.page].name)}`].filter(Boolean).join(' · ');
      if (prefs.follow && st.page !== fmPage) { if (st.page > 0 && LAY.pages[st.page]) select(st.page, 'fm1'); fmPage = st.page; }
      if (st.hash !== seen && !waiting.size && dragging === null) {
        await s1.read(); values = s1.values.slice(); seen = st.hash;
        if (was && (st.slot !== was.slot) && !st.edited) { saved = values.slice(); forget(`The FM-1 loaded ${names[st.slot]}.`); }
        repaint();
      }
    } catch (e) { return lost(e); }
  }
  timer = setTimeout(follow, 400);
}

class PortLink {
  constructor(p) { this.p = p; this.onmessage = null; this.hear = e => this.onmessage && this.onmessage(e.data); p.input.addEventListener('midimessage', this.hear); }
  send(b) { this.p.output.send(b); }
  close() { this.p.input.removeEventListener('midimessage', this.hear); }
}
let trying = false, was = false;
async function connect() {
  if (trying || live) return;
  if (EMU) return connectEmu();
  if (!navigator.requestMIDIAccess) return say('This browser can’t reach USB MIDI. Open this page in Chrome or Edge on a computer.', true);
  trying = true; ui.connect.disabled = true; say('Looking for the FM-1…');
  try {
    if (!access) {
      try { access = await navigator.requestMIDIAccess({ sysex: true }); } catch (_) { throw new Error('MIDI wasn’t allowed. Allow it in the site settings, beside the address, and press Connect again.'); }
      access.addEventListener('statechange', changed);
    }
    const found = await askAll(access);
    if (!found.length) throw new Error('No FM-1 found. Plug it in by USB, switch it on, and press Connect again.');
    say('Reading its controls…');
    let why = '';
    s1 = null;
    for (const p of found) {
      link = new PortLink(p);
      try { s1 = await new S1(link).open(1500); break; } catch (e) {
        link.close(); s1 = null;
        why = /did not answer/.test(e.message) ? `This FM-1 runs ${p.firmware}, which can’t be controlled from here. Install the newest Subtract 101 on the Install tab.` : e.message;
      }
    }
    if (!s1) throw new Error(why);
    await ready();
    say(`Connected: Subtract 101 ${s1.version}.`);
  } catch (e) { live = false; say(e.message, true); }
  trying = false; ui.connect.disabled = false;
}
async function connectEmu() {                                  // (the emulator page: turn it on, then the same messages)
  trying = true; ui.connect.disabled = true; say('Turning the emulator on…');
  try {
    link = await EMU.open();
    say('Reading its controls…');
    s1 = await new S1(link).open(3000);
    await ready();
    say(`Connected to the emulator: Subtract 101 ${s1.version}. Its knobs and these work together.`);
  } catch (e) { live = false; say(`The emulator didn’t answer: ${e.message}`, true); }
  trying = false; ui.connect.disabled = false;
}
async function ready() {                                       // connected: the FM-1's controls, sounds and state
    spec = s1.controls; byKey = new Map(spec.map(c => [c.key, c])); names = await s1.names();
    if (s1.version !== SNAP.version) {                         // (another build: its own words for each value)
      texts = {};
      for (const c of spec) if (c.unit !== LIST) { texts[c.key] = []; for (let v = c.lo; v <= c.hi; v++) texts[c.key].push(await s1.text(c, v)); }
    }
    live = true;
    st = await s1.state();
    if (st.edited && !st.comparing) {                          // the sound as saved, for Reset: read through the FM-1's own A/B
      await tap('FX', 'SEL'); saved = (await s1.read()).slice(); await tap('FX', 'SEL');
    }
    values = (await s1.read()).slice();
    if (!st.edited) saved = values.slice();
    waiting.clear(); busy = false; seen = -1; fmPage = st.page; forget();
    if (prefs.follow && st.page > 0) sel = st.page;
    build();
    was = true; ui.connect.hidden = true;
    follow();
}
function lost(e) {
  if (!live) return;
  live = false; link.close(); clearTimeout(timer); waiting.clear(); endGroup();
  ui.connect.hidden = false; lock();
  if (EMU) return say('The emulator stopped answering. Press Connect to try again.', true);
  say(`The FM-1 is gone${e && !/did not answer/.test(e.message) ? '' : ': it stopped answering'}. Plug it back in, or press Connect.`, true);
}
function changed() {
  if (!link || !link.p) return;
  if (live && link.p.output.state === 'disconnected') lost(new Error('unplugged'));
  else if (!live && !trying && was && !root.hidden) setTimeout(() => { if (!live) connect(); }, 1500);
}

/* ---- the two tabs ---- */
function tab() {
  if (EMU) { root.hidden = false; return; }                    // (the emulator page: always shown, under the FM-1)
  const on = /^#controls\b/.test(location.hash);
  document.body.classList.toggle('s1-on', on); root.hidden = !on;
  document.getElementById('tab-install').setAttribute('aria-selected', !on);
  document.getElementById('tab-controls').setAttribute('aria-selected', on);
  if (on) follow();
  if (on && !live && navigator.permissions) navigator.permissions.query({ name: 'midi', sysex: true }).then(p => { if (p.state === 'granted') connect(); }, () => {});
}
if (!EMU) {
  document.getElementById('tab-install').onclick = () => { history.replaceState(null, '', '#install'); tab(); };
  document.getElementById('tab-controls').onclick = () => { history.replaceState(null, '', '#controls'); tab(); };
  addEventListener('hashchange', tab);
}
addEventListener('pagehide', () => { if (live) link.close(); });
addEventListener('keydown', e => {
  if ((e.ctrlKey || e.metaKey) && !e.shiftKey && e.key.toLowerCase() === 'z' && !root.hidden && live && !/^(INPUT|TEXTAREA)$/.test(document.activeElement?.type === 'range' ? '' : document.activeElement?.tagName || '')) { e.preventDefault(); undoOne(); }
});
shell(); build();
say(EMU ? 'Not connected. Turn the emulator on (click its screen) and these follow it.' : 'Not connected. Showing F01 until you plug in the FM-1 and press Connect.');
tab();
if (EMU) { ui.connect.textContent = 'Turn on and connect'; EMU.onready(() => connect()); }
