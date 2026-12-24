// SPDX-License-Identifier: MPL-2.0
// The installer's Controls tab against the firmware itself: Chrome's Web MIDI is stood in for by the emulator's
// app.wasm (tools/subtract-mcp/sim.mjs), so the page talks to Subtract 101 as it would to an FM-1 over USB.
//   node tests/web/controls_page.mjs "build/site/Subtract 101 Installer.html" app/build/emu/app.wasm
import puppeteer from 'puppeteer-core';
import { readFileSync } from 'node:fs';
import { resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { simLink } from '../../tools/subtract-mcp/sim.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));
const SNAP = JSON.parse(readFileSync(resolve(HERE, '../../web/control/controls.json'), 'utf8'));
const LAY = JSON.parse(readFileSync(resolve(HERE, '../../web/control/layout.json'), 'utf8'));
const B_ENV = 2;                                               // (base/include/plat.h's button order)
const [page_, wasm] = process.argv.slice(2);
const link = simLink(resolve(wasm), { live: true });
let fails = 0;
const check = (ok, what) => { console.log(`  ${ok ? 'ok  ' : 'FAIL'} ${what}`); if (!ok) fails++; };
const wait = ms => new Promise(r => setTimeout(r, ms));
const b = await puppeteer.launch({ executablePath: process.env.CHROME || '/usr/bin/google-chrome', args: ['--no-sandbox'] });
const p = await b.newPage();
await p.setViewport({ width: 1440, height: 800 });
const errs = [];
p.on('pageerror', e => { errs.push(e.message); console.log('    page error:', e.message); });
p.on('dialog', d => d.accept());
await p.exposeFunction('__toFM1', bytes => link.send(bytes));
let dumpWanted = null;                                         // (the test's own read of the firmware's values: DUMP)
link.onmessage = f => {
  if (dumpWanted && f[4] === 0x43) { const w = dumpWanted; dumpWanted = null; w(Array.from(f.slice(5, -1))); }
  p.evaluate(d => window.__fromFM1(d), Array.from(f)).catch(() => {});
};
const firmware = key => new Promise(yes => {                   // a control's value in the firmware itself
  const c = SNAP.controls.find(c => c.key === key);
  dumpWanted = d => yes(((d[c.i * 2] << 7) | d[c.i * 2 + 1]) - 8192);
  link.send([0xF0, 0x7D, 0x53, 0x31, 3, 0xF7]);
});
await p.evaluateOnNewDocument(() => {
  // a stand-in for Web MIDI: one FM-1, its frames to and from the emulator's firmware (the screen reader's HELLO
  // is the platform's on a real FM-1, so it is answered here)
  const ears = new Set();
  const hear = d => ears.forEach(f => f({ data: new Uint8Array(d) }));
  window.__fromFM1 = hear;
  const input = { name: 'FM-1', id: 'in', state: 'connected', open: async () => {}, addEventListener: (t, f) => ears.add(f), removeEventListener: (t, f) => ears.delete(f) };
  const output = { name: 'FM-1', id: 'out', state: 'connected', open: async () => {},
    send: d => { d = Array.from(d); if (d[1] === 0x7D && d[2] === 0x53 && d[3] === 0x52 && d[4] === 1) setTimeout(() => hear([0xF0, 0x7D, 0x53, 0x52, 1, 1, ...[...'Subtract 101'].map(c => c.charCodeAt(0)), 0, 0xF7]), 5); else window.__toFM1(d); } };
  const access = { inputs: new Map([['in', input]]), outputs: new Map([['out', output]]), addEventListener() {}, sysexEnabled: true };
  navigator.requestMIDIAccess = async () => access;
});

// helpers: the page's parts, and the FM-1's own screen (read through the page's Settings)
const open = page => p.evaluate(n => document.querySelector(`.s1-blk[data-page="${n}"]`).dispatchEvent(new MouseEvent('click', { bubbles: true })), page);
const BLOCK = { EDIT: 1, ENV: 2, LFO: 5, FX: 6, SEQ: 8, ARP: 9 };
async function goto(i) {                                       // an FM-1 page: its button's block, then its tab
  const q = LAY.pages[i];
  await open(BLOCK[q.button]);
  if (q.nn > 1) await p.evaluate(t => [...document.querySelectorAll('.s1-tabs button')].find(b => b.textContent.startsWith(t))?.click(), `${q.of}/${q.nn} `);
  await wait(60);
}
const title = () => p.$eval('.s1-editor h2', e => e.textContent);
const value = (key, where = '.s1-stage, .s1-main') => p.evaluate((k, w) => { const e = document.querySelector(`:is(${w}) [data-key="${k}"] input, :is(${w}) [data-key="${k}"] select`); return e ? +e.value : null; }, key, where);
const shown = (key, where = '.s1-stage, .s1-main') => p.evaluate((k, w) => document.querySelector(`:is(${w}) [data-key="${k}"] output`)?.textContent, key, where);
const slide = (key, v, where = '.s1-main') => p.evaluate((k, v, w) => { const r = document.querySelector(`${w} [data-key="${k}"] input`); r.dispatchEvent(new PointerEvent('pointerdown')); r.value = v; r.dispatchEvent(new Event('input')); r.dispatchEvent(new PointerEvent('pointerup')); }, key, v, where);
async function screen() {
  await p.evaluate(() => { const g = document.querySelector('.s1-gear'); g.open = true; g.querySelector('.s1-popbody > button').click(); });
  await wait(400);
  const t = await p.$eval('.s1-screen', e => e.textContent);
  await p.evaluate(() => { document.querySelector('.s1-gear').open = false; });
  return t;
}
const pages = LAY.pages.map((q, i) => i).filter(i => i > 0);

await p.goto('file://' + resolve(page_) + '#controls');
await wait(600);
check(await p.$eval('#s1', e => !e.hidden), 'the Controls tab opens');
check(await p.evaluate(() => document.documentElement.scrollHeight <= 800), 'offline, it fits 1440 x 800 with no scrolling');
await p.click('#s1 .s1-link button');
await p.waitForFunction(() => /Connected/.test(document.getElementById('s1-status').textContent), { timeout: 8000 }).catch(() => {});
check(/Connected: Subtract 101/.test(await p.$eval('#s1-status', e => e.textContent)), 'it connects to the firmware');

// 1-to-1 with the FM-1: the six always in view are PRESETS, ALGORITHM and Home's KNOB 1-4, in that order
const mains = await p.$$eval('.s1-main .s1-c', cs => cs.map(c => [c.querySelector('.s1-knob')?.textContent, c.dataset.key]));
check(JSON.stringify(mains) === JSON.stringify([['PRESETS', 'osc.wave1'], ['ALGORITHM', 'osc.wave2'], ...LAY.pages[0].knobs.map((k, n) => [`KNOB ${n + 1}`, k])]),
  'always in view: PRESETS, ALGORITHM, then Home’s KNOB 1-4 (OSC MIX, DETUNE, CUTOFF, RESONANCE)');

// every page: KNOB 1-4 where the FM-1 has them, with the FM-1's labels and explanations word for word
let places = true, words = true, labels = true;
const reached = new Set(mains.map(m => m[1]));
for (const i of pages) {
  await goto(i);
  const got = await p.$$eval('.s1-editor .s1-knobs > .s1-c', cs => cs.map(c => ({ knob: c.querySelector('.s1-knob')?.textContent, key: c.dataset.key || c.dataset.off || null, name: c.querySelector('.s1-name')?.textContent, ex: c.querySelector('.s1-ex')?.textContent })));
  LAY.pages[i].knobs.forEach((k, n) => {
    const g = got[n] || {};
    if (g.knob !== `KNOB ${n + 1}` || g.key !== k) { places = false; console.log(`    ${LAY.pages[i].name} KNOB ${n + 1}: ${g.key} (the FM-1 has ${k})`); }
    if (k && g.ex !== LAY.explain[k]) { words = false; console.log(`    ${k}: “${g.ex}”`); }
    const c = SNAP.controls.find(c => c.key === k);
    if (c && g.name !== c.label) { labels = false; console.log(`    ${k}: label ${g.name}, the FM-1 says ${c.label}`); }
    if (k) reached.add(k);
  });
}
check(places, 'each page has KNOB 1-4 where the FM-1 has them (app.c PAGE_K), on all 12 pages');
check(labels, 'each control is named as on the FM-1’s screen');
check(words, 'each control’s explanation is the FM-1’s, word for word (app.c explain())');
reached.add('gen.generator');                                  // (chosen by the ARP page shown, as on the FM-1)
const all = SNAP.controls.map(c => c.key).filter(k => k !== 'filter.mode' && k !== 'filter.slope');
const missing = all.filter(k => !reached.has(k));
check(!missing.length, `every control is reachable on the one screen${missing.length ? ': missing ' + missing.join(', ') : ''}`);
await p.click('.s1-views [data-v="all"]');
const listed = await p.$$eval('.s1-all [data-key]', cs => cs.map(c => c.dataset.key));
check(all.every(k => listed.includes(k)), 'All controls lists every control the FM-1 reports');
await p.click('.s1-views [data-v="one"]');

// fits: every page at 1440 x 800 with no scrolling
let tall = [];
for (const i of pages) { await goto(i); const h = await p.evaluate(() => document.documentElement.scrollHeight); if (h > 800) tall.push(`${LAY.pages[i].name} ${h}px`); }
check(!tall.length, `every page fits 1440 x 800 with no scrolling${tall.length ? ': ' + tall.join(', ') : ''}`);

// the cutoff moved on the page: the firmware's value follows
await goto(1);
await slide('filter.cutoff', 40);
await wait(500);
check(/CUTOFF 176 Hz/.test(await screen()), 'a slider moved on the page changes the FM-1 (its screen says CUTOFF 176 Hz)');
// KNOB 3 turned on the FM-1 (Home: the cutoff): the page follows
link.ex.web_enc(5, 10);
await wait(1200);
check(await value('filter.cutoff', '.s1-main') > 40, 'a knob turned on the FM-1 shows on the page');
check(/EDITED/.test(await p.$eval('.s1-where', e => e.textContent)), 'the page says the patch is edited');

// Reset: back to the value of the sound as loaded
const was = await value('filter.cutoff', '.s1-main');
await p.click('.s1-main [data-key="filter.cutoff"] .s1-reset');
await wait(600);
const saved = SNAP.values[SNAP.controls.find(c => c.key === 'filter.cutoff').i];
check(await value('filter.cutoff', '.s1-main') === saved && was !== saved, `Reset puts CUTOFF back to the loaded sound’s ${await shown('filter.cutoff', '.s1-main')}`);
check(await firmware('filter.cutoff') === saved, 'and the FM-1 has it');

// a drag on the drawn envelope: the FM-1 gets the values; one drag is one Undo step
await goto(4);
const before = await value('amp_env.release');
const pt = (await p.$$('.s1-drawwrap .s1-pt'))[2];                // (Release: KNOB 4)
const bx = await pt.boundingBox();
await p.mouse.move(bx.x + bx.width / 2, bx.y + bx.height / 2);
await p.mouse.down();
for (let n = 1; n <= 8; n++) { await p.mouse.move(bx.x + bx.width / 2 + n * 10, bx.y + bx.height / 2, { steps: 2 }); await wait(30); }
await p.mouse.up();
await wait(600);
const after = await value('amp_env.release'), txt = await shown('amp_env.release');
check(after > before, `dragging the envelope’s Release point raises RELEASE (${before} to ${after})`);
check(await firmware('amp_env.release') === after, `the FM-1 has the dragged value (RELEASE ${txt}, ${after})`);
await p.click('.s1-bar button[title^="Undo"]');
await wait(600);
const back = await shown('amp_env.release');
check(await value('amp_env.release') === before, `one Undo takes back the whole drag (RELEASE ${back} again)`);
check(await firmware('amp_env.release') === before, 'and the FM-1 follows the Undo');

// keyboard: a block chosen with Enter, a slider moved with the arrows
await p.evaluate(() => document.querySelector('.s1-blk[data-page="5"]').focus());
await p.keyboard.press('Enter');
check(/^LFO/.test(await title()), 'a part of the picture opens with the keyboard (Enter on LFO)');
const r0 = await value('lfo.depth');
await p.focus('.s1-editor [data-key="lfo.depth"] input');
await p.keyboard.press('ArrowRight'); await p.keyboard.press('ArrowRight');
await wait(500);
check(await value('lfo.depth') === r0 + 2 && await firmware('lfo.depth') === r0 + 2, 'arrow keys move a slider, a step each, and the FM-1 follows');

// A/B Compare is the FM-1's own (SEL + FX): A is the sound as saved, and the edits come back
await slide('filter.cutoff', 30);
await wait(500);
await p.click('.s1-bar button[title^="SEL + FX"]');
await wait(1200);
check(/comparing/.test(await p.$eval('.s1-where', e => e.textContent)) && await value('filter.cutoff', '.s1-main') === saved, 'Compare plays A: the sound as saved');
await p.click('.s1-bar button[title^="SEL + FX"]');
await wait(1200);
check(!/comparing/.test(await p.$eval('.s1-where', e => e.textContent)) && await value('filter.cutoff', '.s1-main') === 30, 'Compare again: the edits are back');

// the FM-1's ENV button pressed: the page opens what the FM-1 shows
await goto(8);
link.ex.web_buttons(1 << B_ENV); await wait(150); link.ex.web_buttons(0);
await wait(1200);
check(/^Filter/.test(await title()), 'a page opened on the FM-1 opens here too (ENV: Filter)');

// another patch, from the page
await p.select('#s1-slot', '2');
await wait(1200);
check(/F03/.test(await p.$eval('#s1-slot', s => s.selectedOptions[0].textContent)) && !/EDITED/.test(await p.$eval('.s1-where', e => e.textContent)), 'a patch chosen on the page loads (F03, not edited)');

// touch: every control at least 44px (the reset buttons are 32px drawn, 44px to touch)
const small = await p.$$eval('.s1-bar :is(button, select, summary), .s1-stage :is(button, select, input), .s1-main :is(button, select, input)', es => es
  .filter(e => e.offsetParent && !e.classList.contains('s1-reset')).map(e => [e.getBoundingClientRect(), e]).filter(([r]) => r.height < 44 || r.width < 44).map(([r, e]) => `${e.textContent || e.type} ${Math.round(r.width)}x${Math.round(r.height)}`));
check(!small.length, `every button, menu and slider is at least 44px${small.length ? ': ' + small.join(', ') : ''}`);
const blocks = await p.$$eval('.s1-blk .s1-hit', es => es.map(e => e.getBoundingClientRect()).filter(r => r.height < 44 || r.width < 44).length);
check(!blocks, 'each block of the picture is at least 44px to touch');

// a phone: stacked, nothing wider than the screen
await p.setViewport({ width: 390, height: 750 });
await wait(300);
check(await p.evaluate(() => document.documentElement.scrollWidth <= 390), 'at 390px wide, nothing runs off the side');
check(await p.evaluate(() => getComputedStyle(document.querySelector('.s1-parts')).display !== 'none'), 'at 390px, the parts are buttons too (the picture is too small to touch)');
check(!errs.length, 'no errors on the page' + (errs.length ? ': ' + errs.join('; ') : ''));
await b.close(); link.close();
console.log(fails ? `controls page: ${fails} failed` : 'controls page: all checks passed');
process.exit(fails ? 1 : 0);
