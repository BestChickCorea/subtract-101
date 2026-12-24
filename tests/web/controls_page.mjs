// SPDX-License-Identifier: MPL-2.0
// The installer's Controls tab against the firmware itself: Chrome's Web MIDI is stood in for by the emulator's
// app.wasm (tools/subtract-mcp/sim.mjs), so the page talks to Subtract 101 as it would to an FM-1 over USB.
//   node tests/web/controls_page.mjs "build/site/Subtract 101 Installer.html" app/build/emu/app.wasm
import puppeteer from 'puppeteer-core';
import { resolve } from 'node:path';
import { simLink } from '../../tools/subtract-mcp/sim.mjs';

const [page_, wasm] = process.argv.slice(2);
const link = simLink(resolve(wasm), { live: true });
let fails = 0;
const check = (ok, what) => { console.log(`  ${ok ? 'ok  ' : 'FAIL'} ${what}`); if (!ok) fails++; };
const b = await puppeteer.launch({ executablePath: process.env.CHROME || '/usr/bin/google-chrome', args: ['--no-sandbox'] });
const p = await b.newPage();
const errs = [];
p.on('pageerror', e => errs.push(e.message));
await p.exposeFunction('__toFM1', bytes => link.send(bytes));
link.onmessage = f => p.evaluate(d => window.__fromFM1(d), Array.from(f)).catch(() => {});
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
await p.goto('file://' + resolve(page_) + '#controls');
await new Promise(r => setTimeout(r, 600));
check(await p.$eval('#s1', e => !e.hidden), 'the Controls tab opens');
await p.click('#s1 .s1-link button');
await p.waitForFunction(() => /Connected/.test(document.getElementById('s1-status').textContent), { timeout: 8000 }).catch(() => {});
check(/Connected: Subtract 101/.test(await p.$eval('#s1-status', e => e.textContent)), 'it connects to the firmware');
// the cutoff moved on the page: the firmware's value follows
const cut = await p.$$eval('#s1 label', ls => ls.find(l => l.textContent === 'Cutoff').htmlFor);
await p.$eval('#' + cut, r => { r.value = 40; r.dispatchEvent(new Event('input')); r.dispatchEvent(new Event('change')); });
await new Promise(r => setTimeout(r, 500));
await p.click('.s1-screenrow button');
await new Promise(r => setTimeout(r, 400));
check(/CUTOFF 176 Hz/.test(await p.$eval('.s1-screen', e => e.textContent)), 'a slider moved on the page changes the FM-1 (its screen says CUTOFF 176 Hz)');
// KNOB 3 turned on the FM-1 (Home: the cutoff): the page follows
link.ex.web_enc(5, 10);
await new Promise(r => setTimeout(r, 1200));
check(await p.$eval('#' + cut, r => +r.value) > 40, 'a knob turned on the FM-1 shows on the page');
check(/EDITED/.test(await p.$eval('.s1-where', e => e.textContent)), 'the page says the patch is edited');
// another patch, from the page
await p.select('#s1-slot', '2');
await new Promise(r => setTimeout(r, 1200));
check(/F03/.test(await p.$eval('#s1-slot', s => s.selectedOptions[0].textContent)) && !/EDITED/.test(await p.$eval('.s1-where', e => e.textContent)), 'a patch chosen on the page loads (F03, not edited)');
check(!errs.length, 'no errors on the page' + (errs.length ? ': ' + errs.join('; ') : ''));
await b.close(); link.close();
console.log(fails ? `controls page: ${fails} failed` : 'controls page: all checks passed');
process.exit(fails ? 1 : 0);
