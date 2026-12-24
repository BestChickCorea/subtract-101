// SPDX-License-Identifier: MPL-2.0
// The emulator page's Controls (web/control/panel.js under the emulated FM-1): turned on in Chrome, the panel works
// the firmware in the page, and the emulated FM-1's own knobs and buttons still work, each following the other.
//   node tests/web/emu_controls.mjs "Subtract 101 Emulator.html"     (tools/make_emulator.py makes it)
import puppeteer from 'puppeteer-core';
import { resolve } from 'node:path';

const [page_] = process.argv.slice(2);
let fails = 0;
const check = (ok, what) => { console.log(`  ${ok ? 'ok  ' : 'FAIL'} ${what}`); if (!ok) fails++; };
const wait = ms => new Promise(r => setTimeout(r, ms));
const b = await puppeteer.launch({ executablePath: process.env.CHROME || '/usr/bin/google-chrome', args: ['--no-sandbox', '--autoplay-policy=no-user-gesture-required'] });
const p = await b.newPage();
await p.setViewport({ width: 1440, height: 900 });
const errs = [];
p.on('pageerror', e => errs.push(e.message));
const said = () => p.$eval('#saidText', e => e.textContent);
const value = key => p.evaluate(k => { const e = document.querySelector(`#s1 .s1-main [data-key="${k}"] input`); return e ? +e.value : null; }, key);

await p.goto('file://' + resolve(page_));
await wait(500);
check(await p.$eval('#s1', e => !e.hidden && !!e.querySelector('.s1-main')), 'the Controls are on the emulator page, under the FM-1');
await p.click('.off');                                        // (turning the emulator on connects them)
await p.waitForFunction(() => /Connected to the emulator/.test(document.getElementById('s1-status').textContent), { timeout: 15000 }).catch(() => {});
check(/Connected to the emulator/.test(await p.$eval('#s1-status', e => e.textContent)), 'turning the emulator on connects the Controls to its firmware');

// the panel works the emulated FM-1: what it says (its screen reader's words) follows
await p.evaluate(() => { const r = document.querySelector('#s1 .s1-main [data-key="filter.cutoff"] input'); r.dispatchEvent(new PointerEvent('pointerdown')); r.value = 40; r.dispatchEvent(new Event('input')); r.dispatchEvent(new PointerEvent('pointerup')); });
await wait(600);

// the emulated FM-1's own knob (KNOB 3 on Home: the cutoff, the 6 key) still works, and the Controls follow it
await p.evaluate(() => document.activeElement?.blur());
for (let n = 0; n < 6; n++) { await p.keyboard.press('Digit6'); await wait(40); }
await wait(1000);
const now = await value('filter.cutoff');
check(now > 40, `KNOB 3 turned on the emulated FM-1 shows in the Controls (CUTOFF ${now})`);
check(now === 46, 'the slider had changed the emulated FM-1: its knob went on from 40, the value set in the Controls, six steps to 46');
check(/CUTOFF/.test(await said()), `and it says so (“${await said()}”)`);

// its ENV button pressed: the Controls open what it shows (Filter)
await p.evaluate(() => { const bt = [...document.querySelectorAll('#dev .btn')].find(x => x.textContent === 'ENV'); bt.dispatchEvent(new PointerEvent('pointerdown', { pointerId: 1 })); });
await wait(150);
await p.evaluate(() => { const bt = [...document.querySelectorAll('#dev .btn')].find(x => x.textContent === 'ENV'); bt.dispatchEvent(new PointerEvent('pointerup', { pointerId: 1 })); });
await wait(1200);
check(/^Filter/.test(await p.$eval('#s1 .s1-editor h2', e => e.textContent)), 'ENV pressed on the emulated FM-1 opens Filter in the Controls too');

// keys pressed in the Controls stay theirs: an arrow on a slider doesn't also turn the emulator's SELECT
const slot = await p.$eval('#s1-slot', s => s.value);
await p.focus('#s1 .s1-main [data-key="filter.resonance"] input');
await p.keyboard.press('ArrowRight');
await wait(800);
check(await p.$eval('#s1-slot', s => s.value) === slot && await value('filter.resonance') === 1, 'an arrow key in the Controls moves its slider only (the emulator’s SELECT stays)');
check(!errs.length, 'no errors on the page' + (errs.length ? ': ' + errs.join('; ') : ''));
await b.close();
console.log(fails ? `emulator controls: ${fails} failed` : 'emulator controls: all checks passed');
process.exit(fails ? 1 : 0);
