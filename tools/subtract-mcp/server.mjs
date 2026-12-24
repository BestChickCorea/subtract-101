#!/usr/bin/env node
// SPDX-License-Identifier: MPL-2.0
// Subtract 101 on an M-VAVE FM-1, for an assistant doing quality assurance: a Model Context Protocol server (stdio,
// JSON-RPC, one message a line). It reads and sets every control, presses the buttons, turns the knobs, plays notes,
// reads the screen in words, and runs checks (qa_*) that report what passed.
//   node server.mjs                    the FM-1 on USB
//   node server.mjs --sim app.wasm     the firmware itself in its place (app/build/emu/app.wasm): it can also measure
//                                      what it plays
// The messages are web/control/s1.js, the installer page's own.
import { createInterface } from 'node:readline';
import { readFileSync } from 'node:fs';
import { S1, LIST, BUTTONS, ENCODERS, PAGES } from '../../web/control/s1.js';

const VERSION = JSON.parse(readFileSync(new URL('./package.json', import.meta.url), 'utf8')).version;
const simAt = process.argv.indexOf('--sim');

/* ---- the FM-1 ---- */
let s1 = null;
const sim = () => (s1 && s1.link.level ? s1.link : null);
const wait = ms => (sim() ? (sim().run(ms), Promise.resolve()) : new Promise(r => setTimeout(r, ms)));
async function usbLinks() {
  let midi;
  try { const m = await import('@julusian/midi'); midi = m.default ?? m; } catch (e) { throw new Error(`USB MIDI isn't installed: run "npm install" in tools/subtract-mcp (${e.message}).`); }
  const probe = K => { const p = new K(), n = Array.from({ length: p.getPortCount() }, (_, i) => p.getPortName(i)); p.destroy?.(); return n; };
  const ins = probe(midi.Input), outs = probe(midi.Output), bare = s => s.replace(/\s+\d+$/, '').toLowerCase();
  const like = s => /subtract/i.test(s) ? 0 : /fm-?1|usb-?midi/i.test(s) ? 1 : 9;
  return ins.map((name, i) => ({ name, i, o: outs.indexOf(name) >= 0 ? outs.indexOf(name) : outs.findIndex(o => bare(o) === bare(name)) }))
    .filter(p => p.o >= 0 && like(p.name) < 9 && !/bluetooth/i.test(p.name)).sort((a, b) => like(a.name) - like(b.name))
    .map(p => () => {
      const input = new midi.Input(), output = new midi.Output();
      const link = { onmessage: null, send: d => output.sendMessage(d), close() { try { input.closePort(); output.closePort(); input.destroy?.(); output.destroy?.(); } catch (_) { /* unplugged */ } } };
      input.ignoreTypes(false, true, true);
      input.on('message', (_, d) => { if (d[0] === 0xF0 && link.onmessage) link.onmessage(d); });
      input.openPort(p.i); output.openPort(p.o);
      return link;
    });
}
async function fm1() {
  if (s1 && !s1.lost) { try { await s1.read(); return s1; } catch (_) { /* gone: look again */ } }
  if (s1) { s1.link.close(); s1 = null; }
  const links = simAt > 0 ? [(await import('./sim.mjs')).simLink.bind(null, process.argv[simAt + 1])] : await usbLinks();
  let why = '';
  for (const make of links) {
    let link = null;
    try { link = make(); s1 = await new S1(link).open(); s1.names_ = await s1.names(); return s1; } catch (e) { why = e.message; link?.close(); s1 = null; }
  }
  throw new Error(links.length ? `The FM-1 is there but Subtract 101's controls didn't answer (${why}). It needs Subtract 101 0.1.9 or later, and on Windows no other program using its MIDI port (close the installer page).` : 'No FM-1 running Subtract 101 found on USB. Is it plugged in and switched on?');
}

/* ---- words ---- */
const readings = new Map();                                    // control -> every value's words (asked once)
async function words(c) {
  if (c.choices) return c.choices;
  if (!readings.has(c)) { const t = []; for (let v = c.lo; v <= c.hi; v++) t.push(await s1.text(c, v)); readings.set(c, t); }
  return readings.get(c);
}
const say = async c => `${c.key} = ${(await words(c))[s1.get(c) - c.lo]} (${s1.get(c)})`;
/* a value as a person might give it: the number the FM-1 stores, a choice's name, or the words the screen shows */
async function valueOf(c, v) {
  if (typeof v === 'number') return Math.round(v);
  const s = String(v).trim().toUpperCase(), w = await words(c);
  if (/^-?\d+$/.test(s) && !c.choices) {
    const n = w.findIndex(t => t.toUpperCase() === s);
    return n >= 0 ? c.lo + n : +s;
  }
  let n = w.findIndex(t => t.toUpperCase() === s);
  if (n < 0) n = w.findIndex(t => t.toUpperCase().replace(/\s+/g, '') === s.replace(/\s+/g, ''));
  if (n < 0) {                                                 // the nearest reading of a number with a unit
    const want = parseFloat(s) * (/K(HZ)?$/.test(s) && !/KHZ/.test(w.join()) ? 1000 : 1);
    const num = t => parseFloat(t) * (/kHz/i.test(t) ? 1000 : /\bs$/i.test(t) && !/ms/i.test(t) ? 1000 : 1);
    if (!Number.isNaN(want)) n = w.reduce((best, t, i) => (Math.abs(num(t) - want) < Math.abs(num(w[best]) - want) ? i : best), 0);
  }
  if (n < 0) throw new Error(`${c.key}: "${v}" is not one of its values (${c.choices ? c.choices.join(', ') : `${w[0]} to ${w[w.length - 1]}`}).`);
  return c.lo + n;
}
const slotOf = x => {
  const s = String(x).toUpperCase().match(/^([FU])\s*0*(\d+)$/);
  if (s) { const n = +s[2]; if (n < 1 || n > 64) throw new Error('Slots go from 01 to 64.'); return (s[1] === 'U' ? s1.factory : 0) + n - 1; }
  if (Number.isInteger(+x) && +x >= 0 && +x < s1.slots) return +x;
  throw new Error(`"${x}" is no slot: F01 to F64, or U01 to U64.`);
};
const status = async () => {
  const st = await s1.state();
  return [`Subtract 101 ${s1.version}${sim() ? ' (the firmware in the emulator, not an FM-1)' : ''}.`,
    `Patch: ${s1.names_[st.slot]}${st.edited ? ', EDITED (not saved)' : ''}${st.comparing ? ', comparing with the saved one' : ''}.`,
    `Page: ${PAGES[st.page] ?? st.page}${st.settings ? ', the settings open' : ''}${st.saving ? ', the save screen open' : ''}.`,
    st.lesson ? `In the Learning Hub${st.lesson.mode === 2 ? `: chapter ${st.lesson.chapter}, step ${st.lesson.step + 1}` : ''}.` : '',
    `Voices sounding: ${st.voices}. CPU ${st.cpu}%.${st.playing ? ' The rhythm generator is playing.' : ''}${st.zoom ? ' Zoom is on.' : ''}`,
    st.message ? `On screen: ${st.message}` : ''].filter(Boolean).join('\n');
};
const PAGE_BUTTON = { Oscillators: 'EDIT', Filter: 'ENV', LFO: 'LFO', 'Delay & chorus': 'FX', Voice: 'SEQ', Arpeggio: 'ARP', Home: 'HOME' };
async function press(b, ms = 80) { await s1.button(b, 1); await wait(ms); await s1.button(b, 0); await wait(120); }
async function sound(notes, ms, vel = 100) {
  for (const n of notes) await s1.note(n, vel);
  const lv = sim() ? sim().level(ms) : (await wait(ms), null);
  for (const n of notes) await s1.note(n, 0);
  return lv;
}

/* ---- the checks ---- */
async function qaControls() {
  const bad = [], st = await s1.state();
  if (st.lesson) throw new Error('Leave the Learning Hub first (HOME): lessons lock some controls.');
  for (const c of s1.controls) {
    const was = s1.get(c), mid = Math.round((c.lo + c.hi) / 2);
    for (const [want, ask] of [[c.lo, c.lo], [c.hi, c.hi], [mid, mid], [c.lo, c.lo - 5], [c.hi, c.hi + 5]]) {
      const [got] = await s1.set([[c, ask]]);
      if (got !== want) bad.push(`${c.key}: asked ${ask}, got ${got} (expected ${want})`);
    }
    const w = await words(c);
    if (w.some(t => !t || t.length > 23)) bad.push(`${c.key}: a value with no words, or too long for the screen`);
    await s1.set([[c, was]]);
  }
  const edited = (await s1.state()).edited;
  return `${s1.controls.length} controls, each set to its lowest, highest and middle value and past both ends: ${bad.length ? `${bad.length} problems:\n${bad.join('\n')}` : 'every one took its value, and held at its ends'}.\nEvery value has words${bad.some(b => /words/.test(b)) ? ', except as above' : ''}. All put back as they were${edited === st.edited ? '' : ' (the patch now reads EDITED: load it again to clear that)'}.`;
}
async function qaPages() {
  const bad = [], seen = [];
  /* ARP opens the generator page last shown, then steps on: its four pages in turn, from wherever it starts */
  const GEN = ['Arpeggio', 'Chords', 'Euclid', 'Turing'];
  const want = [['EDIT', 'Oscillators'], ['ENV', 'Filter'], ['ENV', 'Filter envelope'], ['ENV', 'Amp envelope'], ['ENV', 'Filter'],
    ['LFO', 'LFO'], ['FX', 'Delay & chorus'], ['FX', 'Reverb'], ['SEQ', 'Voice'], ['ARP', null], ['ARP', 1],
    ['ARP', 2], ['ARP', 3], ['ARP', 4], ['HOME', 'Home']];
  let gen0 = -1;
  await press('HOME');
  for (const [b, w] of want) {
    await press(b);
    const st = await s1.state(), words_ = await s1.screen(), got = PAGES[st.page];
    let page = w;
    if (w === null) { gen0 = GEN.indexOf(got); page = gen0 >= 0 ? got : 'a generator page'; }
    else if (typeof w === 'number') page = GEN[(gen0 + w) % 4];
    seen.push(`${b} -> ${got}`);
    if (got !== page) bad.push(`${b} opened ${got}, expected ${page}`);
    if (!words_ || words_.length < 10) bad.push(`${got}: the screen has no words to read`);
  }
  return `${want.length} button presses through every page: ${bad.length ? `${bad.length} problems:\n${bad.join('\n')}` : 'each opened the page it should, and each page reads aloud'}.\n${seen.join(', ')}.`;
}
async function qaPatches({ seconds = 0.8 } = {}) {
  const st = await s1.state(), rows = [], bad = [];
  if (st.lesson) throw new Error('Leave the Learning Hub first (HOME).');
  for (let i = 0; i < s1.factory; i++) {
    await s1.load(i); await wait(60);
    const now = await s1.state();
    if (now.slot !== i) bad.push(`${s1.names_[i]} did not load`);
    if (now.edited) bad.push(`${s1.names_[i]} reads EDITED straight after loading`);
    const lv = await sound([48, 55, 60], seconds * 1000);
    await wait(400);
    rows.push({ name: s1.names_[i], lv });
  }
  await s1.load(st.slot);
  if (!sim()) return `${s1.factory} factory patches loaded one by one, a chord played on each: ${bad.length ? bad.join('\n') : 'all loaded, none EDITED'}. On an FM-1 this can't hear them: listen for any that are silent, much louder or much quieter than the rest. ${s1.names_[st.slot]} is loaded again.`;
  const db = rows.map(r => r.lv.rms_db).sort((a, b) => a - b), med = db[db.length >> 1];
  const silent = rows.filter(r => r.lv.rms_db < -70), clip = rows.filter(r => r.lv.peak_db > -0.5);
  const odd = rows.filter(r => Math.abs(r.lv.rms_db - med) > 6 && !silent.includes(r));
  silent.forEach(r => bad.push(`${r.name} is silent (${r.lv.rms_db} dB)`));
  clip.forEach(r => bad.push(`${r.name} reaches full scale (peak ${r.lv.peak_db} dB): it may clip`));
  return `${rows.length} factory patches, a chord (C3 G3 C4) for ${seconds} s each, measured: median ${med} dB RMS, ${db[0]} to ${db[db.length - 1]} dB.\n` +
    (bad.length ? `Problems: ${bad.join('; ')}.\n` : 'None silent, none clipping, all loaded and none EDITED.\n') +
    (odd.length ? `For listening, not wrong in themselves: ${odd.map(r => `${r.name} ${r.lv.rms_db} dB`).join(', ')} measured more than 6 dB from the median over this short chord (plucks and drums die away, pads swell; the factory bank is levelled on its own test).` : 'None more than 6 dB from the median.') +
    `\n${s1.names_[st.slot]} is loaded again.`;
}

/* ---- the tools ---- */
const TOOLS = [
  { name: 'fm1_status', title: 'What the FM-1 is doing', read: true, description: 'The patch, whether it is edited, the page, the Learning Hub, voices sounding, CPU, and the message on screen.', props: {}, run: status },
  { name: 'read_screen', title: 'Read the screen', read: true, description: 'What the screen shows, in words, as SEL reads it aloud for a screen reader.', props: {}, async run() { return await s1.screen(); } },
  { name: 'list_parameters', title: 'Every control', read: true, description: 'Every control by name (key), with its range in words and its value now. search narrows it (part of a key or label).',
    props: { search: { type: 'string' } },
    async run({ search = '' }) {
      const s = search.toLowerCase(), cs = s1.controls.filter(c => !s || c.key.includes(s) || c.label.toLowerCase().includes(s));
      if (!cs.length) throw new Error(`Nothing matches "${search}". Groups: osc, filter, filter_env, amp_env, lfo, delay, reverb, chorus, voice, patch, gen, arp, chords, euclid, turing.`);
      const out = [];
      for (const c of cs) { const w = await words(c); out.push(`${c.key} (${c.label}${c.scope ? ', a setting' : ''}): ${c.choices ? c.choices.join(' | ') : `${w[0]} to ${w[w.length - 1]}, ${c.lo}..${c.hi}`}; now ${w[s1.get(c) - c.lo]}`); }
      return out.join('\n');
    } },
  { name: 'describe_sound', title: 'Every value of the patch', read: true, description: 'Every control of the patch and the rhythm generator, with its value in words.', props: {},
    async run() { const out = [(await status()).split('\n')[1]]; for (const c of s1.controls) out.push(await say(c)); return out.join('\n'); } },
  { name: 'set_parameters', title: 'Change controls', description: 'Sets controls by key, several at once. A value can be the number the FM-1 stores, a choice\'s name, or the words the screen shows ("650 Hz", "SAW", "-12 st"); the nearest reading is used. In a lesson, controls its step locks stay as they were. The patch reads EDITED until saved or reloaded.',
    props: { changes: { type: 'array', items: { type: 'object', properties: { name: { type: 'string' }, value: { type: ['number', 'string'] } }, required: ['name', 'value'] } } }, need: ['changes'],
    async run({ changes }) {
      const list = [];
      for (const ch of changes) { const c = s1.control(ch.name); list.push([c, await valueOf(c, ch.value)]); }
      const got = await s1.set(list), out = [];
      for (const [n, [c, v]] of list.entries()) out.push(`${c.key} -> ${(await words(c))[got[n] - c.lo]}${got[n] !== v ? ` (asked ${v}: ${c.scope === 0 && (await s1.state()).lesson ? 'locked in this lesson step' : 'clamped'})` : ''}`);
      return out.join('\n');
    } },
  { name: 'list_patches', title: 'The 128 slots', read: true, description: 'Every slot: F01 to F64 (factory) and U01 to U64 (yours).', props: {},
    async run() { s1.names_ = await s1.names(); return s1.names_.join('\n'); } },
  { name: 'load_patch', title: 'Load a patch', description: 'Loads a slot (F01..F64, U01..U64). Unsaved changes to the patch now are lost: ask first if fm1_status says EDITED.',
    props: { slot: { type: 'string' } }, need: ['slot'],
    async run({ slot }) { const i = slotOf(slot); await s1.load(i); await wait(60); return `Loaded ${s1.names_[i]}.`; } },
  { name: 'save_patch', title: 'Save the patch to a user slot', destroy: true, description: 'Saves the sound to U01..U64 for good, over what is there. Only when the person asked to save, and to that slot.',
    props: { slot: { type: 'string', description: 'U01 to U64' }, name: { type: 'string', maxLength: 11 } }, need: ['slot'],
    async run({ slot, name = '' }) {
      const i = slotOf(slot); if (i < s1.factory) throw new Error('Factory slots can\'t be saved over: give U01 to U64.');
      const was = s1.names_[i]; await s1.save(i - s1.factory, name); await wait(300); s1.names_ = await s1.names();
      return `Saved as ${s1.names_[i]} (${was} was there).`;
    } },
  { name: 'play_notes', title: 'Play notes', description: 'Plays notes (MIDI numbers, 60 = middle C) together for a while, then lets go. With the emulator\'s firmware it measures how loud they were.',
    props: { notes: { type: 'array', items: { type: 'integer', minimum: 0, maximum: 127 } }, seconds: { type: 'number', minimum: 0.05, maximum: 10 }, velocity: { type: 'integer', minimum: 1, maximum: 127 } }, need: ['notes'],
    async run({ notes, seconds = 1, velocity = 100 }) {
      const lv = await sound(notes, seconds * 1000, velocity);
      return `Played ${notes.join(', ')} for ${seconds} s.${lv ? ` Measured: ${lv.rms_db} dB RMS, peak ${lv.peak_db} dB.` : ' Listen on the FM-1.'}`;
    } },
  { name: 'press_button', title: 'Press a button', description: `Presses a button as a finger would (held for hold_ms). With: another button held down at the same time (for SEL + GLO and the like). Buttons: ${BUTTONS.join(', ')}.`,
    props: { button: { type: 'string', enum: BUTTONS }, hold_ms: { type: 'integer', minimum: 20, maximum: 5000 }, with: { type: 'string', enum: BUTTONS } }, need: ['button'],
    async run({ button, hold_ms = 80, with: w }) {
      if (w) { await s1.button(w, 1); await wait(40); }
      await press(button, hold_ms);
      if (w) { await s1.button(w, 0); await wait(120); }
      return `${w ? w + ' + ' : ''}${button} pressed.\n${await status()}`;
    } },
  { name: 'turn_knob', title: 'Turn a knob', description: `Turns an encoder by clicks (+ clockwise). Knobs: ${ENCODERS.join(', ')}.`,
    props: { knob: { type: 'string', enum: ENCODERS }, clicks: { type: 'integer', minimum: -64, maximum: 63 } }, need: ['knob', 'clicks'],
    async run({ knob, clicks }) { await s1.turn(knob, clicks); await wait(80); return `${knob} turned ${clicks}.\n${await status()}`; } },
  { name: 'panic', title: 'Silence', description: 'Lets go of every note.', props: {}, async run() { await s1.panic(); return 'All notes off.'; } },
  { name: 'qa_controls', title: 'Check every control', description: 'Sets each control to its lowest, highest and middle value and past both ends, checks the FM-1 takes and holds each, that every value has words that fit the screen, then puts each back.', props: {}, run: qaControls },
  { name: 'qa_pages', title: 'Check every page', description: 'Presses each page button in turn (EDIT, ENV x4, LFO, FX x2, SEQ, ARP x4, HOME), checks each opens the page it should and that its screen reads aloud.', props: {}, run: qaPages },
  { name: 'qa_patches', title: 'Check the factory patches', description: 'Loads all 64 factory patches one by one and plays a chord on each; checks each loads and is not EDITED, and with the emulator\'s firmware measures each one\'s loudness and names any far from the rest. Loads the patch from before again at the end.',
    props: { seconds: { type: 'number', minimum: 0.2, maximum: 4 } }, run: qaPatches },
  { name: 'qa_report', title: 'Run every check', description: 'qa_pages, qa_controls and qa_patches, one after another, with a summary.', props: {},
    async run() { const r = []; for (const [n, f] of [['Pages', qaPages], ['Controls', qaControls], ['Factory patches', qaPatches]]) { try { r.push(`## ${n}\n${await f()}`); } catch (e) { r.push(`## ${n}\nCould not run: ${e.message}`); } } return r.join('\n\n'); } },
];
const toolList = () => TOOLS.map(t => ({ name: t.name, title: t.title, description: t.description,
  inputSchema: { type: 'object', properties: t.props, ...(t.need ? { required: t.need } : {}), additionalProperties: false },
  annotations: { title: t.title, readOnlyHint: !!t.read, destructiveHint: !!t.destroy, openWorldHint: false } }));

/* ---- JSON-RPC ---- */
const INSTRUCTIONS = 'Subtract 101 is a subtractive synth and learning firmware on an M-VAVE FM-1, plugged in over USB (or, with --sim, the same firmware running in the emulator). Use it for quality assurance: read fm1_status first; qa_report runs every check. You can\'t hear the FM-1 (the emulator\'s firmware can be measured), so for sound, say what to listen for. Never save a patch unless the person asks, and ask before loading over an EDITED patch.';
const out = m => process.stdout.write(JSON.stringify({ jsonrpc: '2.0', ...m }) + '\n');
let chain = Promise.resolve();
async function call(id, { name, arguments: args = {} }) {
  const t = TOOLS.find(x => x.name === name);
  if (!t) return out({ id, error: { code: -32602, message: `No tool "${name}"` } });
  try {
    for (const k of t.need || []) if (args[k] === undefined) throw new Error(`"${k}" is missing.`);
    await fm1();
    out({ id, result: { content: [{ type: 'text', text: await t.run(args) }] } });
  } catch (e) { out({ id, result: { content: [{ type: 'text', text: e.message }], isError: true } }); }
}
function serve() {
  createInterface({ input: process.stdin }).on('line', s => {
    if (!s.trim()) return;
    let m; try { m = JSON.parse(s); } catch (_) { return out({ id: null, error: { code: -32700, message: 'Not JSON' } }); }
    if (m.id === undefined) return;                            /* (a notification) */
    if (m.method === 'initialize') return out({ id: m.id, result: { protocolVersion: m.params?.protocolVersion ?? '2025-06-18', capabilities: { tools: {} }, serverInfo: { name: 'subtract-101', title: 'Subtract 101 QA', version: VERSION }, instructions: INSTRUCTIONS } });
    if (m.method === 'ping') return out({ id: m.id, result: {} });
    if (m.method === 'tools/list') return out({ id: m.id, result: { tools: toolList() } });
    if (m.method === 'tools/call') { chain = chain.then(() => call(m.id, m.params || {})); return; }   /* one at a time: it is one instrument */
    out({ id: m.id, error: { code: -32601, message: `No method ${m.method}` } });
  }).on('close', () => chain.then(() => { if (s1) s1.link.close(); process.exit(0); }));
}
if (!process.argv.includes('--tools')) serve(); else console.log(JSON.stringify(toolList()));
