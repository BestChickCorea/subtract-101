// SPDX-License-Identifier: MPL-2.0
// Every control of Subtract 101 at a glance, live over USB: the installer page's Controls tab. The controls are the
// FM-1's own (s1.js asks it); before one is connected, the page shows controls.json (the firmware inside this page,
// with F01 loaded). Nothing is kept on the FM-1 until Save.
import { S1, LIST, GROUPS, PAGES } from './s1.js';
import { askAll } from '../../base/web/fm1ports.js';

const SNAP = /*SNAP*/null;                                     // controls.json
const $ = (tag, props = {}, ...kids) => { const e = document.createElement(tag); for (const [k, v] of Object.entries(props)) k in e ? (e[k] = v) : e.setAttribute(k, v); e.append(...kids); return e; };
const KEEP = new Set(['LFO', 'OSC1', 'OSC2', 'OSC']);            // (said as letters: kept as they are)
const nice = s => s.replace(/^F (?=ATTACK|DECAY|SUSTAIN|RELEASE)/, '').split(' ')
  .map((w, n) => KEEP.has(w) ? w : n ? w.toLowerCase() : w.charAt(0) + w.slice(1).toLowerCase()).join(' ');
const root = document.getElementById('s1');

let s1 = null, link = null, access = null, live = false, spec = SNAP.controls, values = SNAP.values.slice(), names = SNAP.names;
let texts = SNAP.texts, sameFirmware = true, timer = 0, seen = -1, busy = false, dragging = null;
const cells = new Map();                                       // control -> fn(value) that shows it
const waiting = new Map();                                     // control -> newest value, until sent
const ui = {};

const say = (t, bad) => { ui.status.textContent = t; ui.status.classList.toggle('bad', !!bad); };
const reads = (c, v) => c.choices ? c.choices[v - c.lo] ?? String(v) : texts[c.key] && sameFirmware ? texts[c.key][v - c.lo] ?? String(v) : String(v);

/* ---- sending: one message under way at a time, each control's newest value in the next ---- */
function put(c, v) {
  v = Math.min(c.hi, Math.max(c.lo, v));
  values[c.i] = v; paint(c);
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
          if (got[n] !== values[c.i] && c.scope === 0) say(`${nice(c.label)} is locked in this lesson step.`);
          values[c.i] = got[n]; if (dragging !== c) paint(c);
        }
      });
    }
  } catch (e) { lost(e); }
  busy = false;
}
const paint = c => { const f = cells.get(c); if (f) f(values[c.i]); };

/* ---- a control: a slider with its value in words, or a list of its choices ---- */
function control(c) {
  const id = `s1-c${c.i}`, lab = $('label', { htmlFor: id }, nice(c.label));
  if (c.choices) {
    const s = $('select', { id }, ...c.choices.map((t, n) => $('option', { value: c.lo + n }, t)));
    s.onchange = () => put(c, +s.value);
    cells.set(c, v => { s.value = v; });
    paint(c);
    return $('div', { className: 's1-c' }, lab, s);
  }
  const r = $('input', { type: 'range', id, min: c.lo, max: c.hi, step: 1 }), o = $('output', { htmlFor: id });
  r.oninput = () => { dragging = c; put(c, +r.value); };
  r.onchange = () => { dragging = null; };
  cells.set(c, v => {
    r.value = v; o.textContent = reads(c, v); r.setAttribute('aria-valuetext', o.textContent);
    r.style.setProperty('--at', `${((v - c.lo) * 100) / (c.hi - c.lo || 1)}%`);
  });
  paint(c);
  return $('div', { className: 's1-c' }, lab, r, o);
}

/* ---- the page ---- */
function shell() {
  ui.status = $('p', { id: 's1-status', role: 'status', 'aria-live': 'polite' });
  ui.connect = $('button', { type: 'button', onclick: connect }, 'Connect');
  ui.slot = $('select', { id: 's1-slot', 'aria-label': 'Patch' });
  ui.slot.onchange = () => act(() => s1.load(+ui.slot.value), `Loading ${names[+ui.slot.value]}…`);
  ui.where = $('p', { className: 's1-where' });
  ui.saveTo = $('select', { 'aria-label': 'Save to slot' });
  ui.saveName = $('input', { type: 'text', maxLength: 11, placeholder: 'NAME', 'aria-label': 'Name to save under', autocapitalize: 'characters' });
  ui.save = $('button', { type: 'button', className: 'plain', onclick: save }, 'Save');
  ui.panic = $('button', { type: 'button', className: 'plain', onclick: () => act(() => s1.panic(), 'All notes off.') }, 'All notes off');
  ui.screen = $('p', { className: 's1-screen', 'aria-live': 'off' });
  ui.read = $('button', { type: 'button', className: 'plain', onclick: readScreen }, 'Read the screen');
  ui.body = $('div', { className: 's1-body' });
  root.append(
    $('div', { className: 's1-top' },
      $('div', {}, $('h1', {}, 'Controls'), $('p', { className: 's1-dim' }, 'Every control of Subtract 101, live over USB: what you move here is heard at once, and shows on the FM-1. A sound is only kept when you save it.')),
      $('div', { className: 's1-link' }, ui.connect, ui.status)),
    $('div', { className: 's1-bar' }, $('label', { htmlFor: 's1-slot' }, 'Patch'), ui.slot, ui.where, $('span', { className: 'gap' }),
      ui.saveTo, ui.saveName, ui.save, ui.panic),
    $('div', { className: 's1-screenrow' }, ui.read, ui.screen),
    ui.body);
}
function slots() {
  ui.slot.replaceChildren(...names.map((n, i) => $('option', { value: i }, n)));
  ui.saveTo.replaceChildren(...names.slice(SNAP.factory).map((n, i) => $('option', { value: i }, n)));
}
function build() {
  cells.clear();
  const used = new Set();
  ui.body.replaceChildren(...GROUPS.map(([title, re]) => {
    const cs = spec.filter(c => re.test(c.key) && !used.has(c) && c.key !== 'filter.mode' && c.key !== 'filter.slope');
    cs.forEach(c => used.add(c));
    if (!cs.length) return '';
    return $('section', { className: 's1-sec' }, $('h2', {}, title), $('div', { className: 's1-grid' }, ...cs.map(control)));
  }));
  slots();
  lock();
}
const lock = () => root.querySelectorAll('.s1-body input, .s1-body select, .s1-bar select, .s1-bar input, .s1-bar button, .s1-screenrow button')
  .forEach(e => { e.disabled = !live; });

async function act(f, note) {
  if (!live) return;
  try { await f(); if (note) say(note); seen = -1; follow(); } catch (e) { s1.lost ? lost(e) : say(e.message, true); }
}
async function save() {
  const i = +ui.saveTo.value, name = ui.saveName.value.trim();
  if (!confirm(`Save the sound as ${names[SNAP.factory + i].slice(0, 3)}${name ? ' ' + name.toUpperCase() : ''}, over what is there now?`)) return;
  await act(() => s1.save(i, name), 'Saved.');
  try { names = await s1.names(); slots(); } catch (e) { lost(e); }
}
async function readScreen() { if (live) try { ui.screen.textContent = await s1.screen(); ui.screen.setAttribute('aria-live', 'polite'); } catch (e) { lost(e); } }

/* ---- following the FM-1: what it shows, and any value turned on its panel ---- */
async function follow() {
  clearTimeout(timer);
  if (!live) return;
  if (!document.hidden && !root.hidden) {
    try {
      const st = await s1.state();
      ui.slot.value = st.slot;
      ui.where.textContent = `${st.edited ? 'EDITED · ' : ''}${st.lesson ? `in a lesson, chapter ${st.lesson.chapter}, step ${st.lesson.step + 1} · ` : ''}${PAGES[st.page] || ''} page${st.playing ? ' · playing' : ''}`;
      if (st.hash !== seen && !waiting.size && dragging === null) {
        await s1.read(); values = s1.values.slice(); spec.forEach(paint); seen = st.hash;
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
    spec = s1.controls; values = s1.values.slice(); names = await s1.names();
    sameFirmware = s1.version === SNAP.version;
    if (!sameFirmware) {                                        // (another build: its own words for each value)
      texts = {};
      for (const c of spec) if (c.unit !== LIST) { texts[c.key] = []; for (let v = c.lo; v <= c.hi; v++) texts[c.key].push(await s1.text(c, v)); }
      sameFirmware = true;
    }
    live = true; waiting.clear(); busy = false; seen = -1;
    build();
    was = true; ui.connect.hidden = true;
    say(`Connected: Subtract 101 ${s1.version}.`);
    follow();
  } catch (e) { say(e.message, true); }
  trying = false; ui.connect.disabled = false;
}
function lost(e) {
  if (!live) return;
  live = false; link.close(); clearTimeout(timer); waiting.clear();
  ui.connect.hidden = false; lock();
  say(`The FM-1 is gone${e && !/did not answer/.test(e.message) ? '' : ': it stopped answering'}. Plug it back in, or press Connect.`, true);
}
function changed() {
  if (live && link.p.output.state === 'disconnected') lost(new Error('unplugged'));
  else if (!live && !trying && was && !root.hidden) setTimeout(() => { if (!live) connect(); }, 1500);
}

/* ---- the two tabs ---- */
function tab() {
  const on = /^#controls\b/.test(location.hash);
  document.body.classList.toggle('s1-on', on); root.hidden = !on;
  document.getElementById('tab-install').setAttribute('aria-selected', !on);
  document.getElementById('tab-controls').setAttribute('aria-selected', on);
  if (on) follow();
  if (on && !live && navigator.permissions) navigator.permissions.query({ name: 'midi', sysex: true }).then(p => { if (p.state === 'granted') connect(); }, () => {});
}
document.getElementById('tab-install').onclick = () => { history.replaceState(null, '', '#install'); tab(); };
document.getElementById('tab-controls').onclick = () => { history.replaceState(null, '', '#controls'); tab(); };
addEventListener('hashchange', tab);
addEventListener('pagehide', () => { if (live) link.close(); });
shell(); build();
say('Not connected: this is F01, as the firmware inside this page sets it.');
tab();
