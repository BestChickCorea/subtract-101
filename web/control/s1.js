// SPDX-License-Identifier: MPL-2.0
// Subtract 101 from a computer: the messages (app/remote.h). One copy, for the installer page's Controls tab
// (web/control/panel.js), the MCP server (tools/subtract-mcp) and tools/make_controls.mjs.
//
// A link is { send(bytes), onmessage }: send takes a whole SysEx, F0 .. F7; onmessage is set here and called with
// each frame received.

export const PROTO = 1;
const HEAD = [0xF0, 0x7D, 0x53, 0x31];
const CMD = { hello: 1, describe: 2, dump: 3, set: 4, state: 5, act: 6, names: 7, text: 8, screen: 9 };
export const ACT = { load: 1, save: 2, note: 3, panic: 4, button: 5, turn: 6 };
export const BUTTONS = ['FX', 'SEL', 'ENV', 'LFO', 'EDIT', 'GLO', 'HOME', 'SAVE', 'ARP', 'SEQ', 'PLAY', 'REC', 'OCT-', 'OCT+'];
export const ENCODERS = ['SELECT', 'ALGORITHM', 'PRESETS', 'K1', 'K2', 'K3', 'K4'];
export const PAGES = ['Home', 'Oscillators', 'Filter', 'Filter envelope', 'Amp envelope', 'LFO', 'Delay & chorus',
  'Reverb', 'Voice', 'Arpeggio', 'Chords', 'Euclid', 'Turing'];
export const LIST = 100;                      // a control whose values have names (its choices)
const two = v => [(v >> 7) & 127, v & 127], val = v => two(v + 8192), num = (d, i) => (d[i] << 7) | d[i + 1];
const str = d => String.fromCharCode(...d);
const cstrs = d => str(d).split('\0');

export class S1 {
  constructor(link) {
    this.link = link;
    this.waiting = null;
    this.chain = Promise.resolve();
    this.lost = false;
    link.onmessage = d => {
      const w = this.waiting;
      if (w && d.length > 5 && HEAD.every((h, i) => d[i] === h) && (d[4] === (w.cmd | 0x40) || d[4] === 0x7F)) {
        this.waiting = null; clearTimeout(w.timer);
        d[4] === 0x7F ? w.no(new Error(`The FM-1 didn't understand message ${d[5]}.`)) : w.yes(Array.from(d.slice(5, -1)));
      }
    };
  }
  /* one at a time: each answer belongs to the message before it */
  ask(cmd, body = [], ms = 1500) {
    const go = () => new Promise((yes, no) => {
      this.waiting = { cmd, yes, no, timer: setTimeout(() => { this.waiting = null; this.lost = true; no(new Error('The FM-1 did not answer.')); }, ms) };
      try { this.link.send([...HEAD, cmd, ...body, 0xF7]); } catch (e) { clearTimeout(this.waiting.timer); this.waiting = null; this.lost = true; no(e); }
    });
    const p = this.chain.then(go);
    this.chain = p.catch(() => {});
    return p;
  }
  /* HELLO, then every control described, then their values */
  async open(ms = 700) {
    const d = await this.ask(CMD.hello, [], ms);
    this.proto = d[0];
    this.version = str(d.slice(7));
    if (this.proto !== PROTO) throw new Error(`This FM-1 runs Subtract 101 ${this.version}, which speaks another version of the controls: update it, or this page.`);
    this.slots = num(d, 3); this.factory = num(d, 5);
    this.controls = [];
    for (let i = 0, n = num(d, 1); i < n; i++) {
      const q = await this.ask(CMD.describe, two(i)), s = cstrs(q.slice(10));
      this.controls.push({ i, scope: q[2], unit: q[3], lo: num(q, 4) - 8192, hi: num(q, 6) - 8192, detent: num(q, 8) - 8192,
        key: s[0], label: s[1], choices: q[3] === LIST ? s[2].split('\n') : null });
    }
    this.byKey = new Map(this.controls.map(c => [c.key, c]));
    await this.read();
    return this;
  }
  control(key) { const c = typeof key === 'string' ? this.byKey.get(key) : key; if (!c) throw new Error(`No control named ${key}.`); return c; }
  async read() { const d = await this.ask(CMD.dump); this.values = this.controls.map((c, i) => num(d, i * 2) - 8192); return this.values; }
  get(key) { return this.values[this.control(key).i]; }
  /* several at once: [[key or control, value] ..] -> what each became */
  async set(list) {
    const cs = list.map(([k]) => this.control(k));
    const d = await this.ask(CMD.set, list.flatMap(([, v], n) => [...two(cs[n].i), ...val(Math.round(v))]));
    return cs.map((c, n) => (this.values[c.i] = num(d, n * 2) - 8192));
  }
  async text(key, v) { const c = this.control(key); return str(await this.ask(CMD.text, [...two(c.i), ...val(v ?? this.values[c.i])])); }
  async state() {
    const d = await this.ask(CMD.state);
    const s = cstrs(d.slice(13));
    return { hash: (d[0] << 21) | (d[1] << 14) | (d[2] << 7) | d[3], slot: num(d, 4),
      edited: !!(d[6] & 1), comparing: !!(d[6] & 2), saving: !!(d[6] & 4), settings: !!(d[6] & 8), playing: !!(d[6] & 16),
      latch: !!(d[6] & 32), zoom: !!(d[6] & 64), page: d[7], lesson: d[8] ? { mode: d[8], chapter: d[9], step: d[10] } : null,
      voices: d[11], cpu: d[12], name: s[0], message: [s[1] || '', s[2] || ''].filter(Boolean).join(' ') };
  }
  async screen() { return str(await this.ask(CMD.screen)); }
  /* every slot's name: "F01 INIT SAW" .. "U64 ..." */
  async names() {
    const out = [];
    while (out.length < this.slots) {
      const d = await this.ask(CMD.names, two(out.length)), got = cstrs(d.slice(2)).filter(Boolean);
      if (!got.length) break;
      out.push(...got);
    }
    return out;
  }
  async act(action, ...args) {
    const d = await this.ask(CMD.act, [action, ...args.map(a => a & 127)]);
    if (d[1] === 1) throw new Error('The FM-1 is busy (saving, backing up, or in a lesson): try again in a moment.');
    if (d[1] === 2) throw new Error('The FM-1 didn\'t take that.');
  }
  load(slot) { return this.act(ACT.load, ...two(slot)); }
  save(userSlot, name = '') { return this.act(ACT.save, userSlot, ...[...name.toUpperCase().slice(0, 11)].map(ch => ch.charCodeAt(0))); }
  note(n, vel) { return this.act(ACT.note, n, vel); }
  panic() { return this.act(ACT.panic); }
  button(b, down) { return this.act(ACT.button, typeof b === 'string' ? BUTTONS.indexOf(b) : b, down ? 1 : 0); }
  turn(e, clicks) { return this.act(ACT.turn, typeof e === 'string' ? ENCODERS.indexOf(e) : e, 64 + clicks); }
}

/* how the controls fall into the FM-1's own pages (by their keys), for showing them together */
export const GROUPS = [
  ['Oscillators', /^osc\./], ['Filter', /^filter\./], ['Filter envelope', /^filter_env\./], ['Amp envelope', /^amp_env\./],
  ['LFO', /^lfo\./], ['Delay and chorus', /^(delay|chorus)\./], ['Reverb', /^reverb\./], ['Voice and level', /^(voice|patch)\./],
  ['Rhythm generator', /^gen\./], ['Arpeggio', /^arp\./], ['Chords', /^chords\./], ['Euclid', /^euclid\./], ['Turing', /^turing\./],
];
