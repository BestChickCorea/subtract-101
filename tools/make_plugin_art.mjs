#!/usr/bin/env node
// SPDX-License-Identifier: MPL-2.0
// The plugin's picture of the FM-1 (plugin/art/*.png), taken from the emulator page (web/emulator.html) so the two look
// the same: the panel at twice its size, once as it rests and once with every button and key in each state the plugin
// draws (down, lit, dim, down and lit, down and dim). The plugin copies each part from the picture of its state, draws
// the screen and the knobs' pointers itself. Run again when the emulator's panel changes:
//   python3 tools/make_emulator.py app/build/emu/app.wasm /tmp/emu.html && node tools/make_plugin_art.mjs /tmp/emu.html
import puppeteer from 'puppeteer-core';
import { fileURLToPath } from 'node:url';
import { resolve } from 'node:path';

const page_ = resolve(process.argv[2]);
const out = fileURLToPath(new URL('../plugin/art/', import.meta.url));
const b = await puppeteer.launch({ executablePath: process.env.CHROME || '/usr/bin/google-chrome', args: ['--no-sandbox'] });
const p = await b.newPage();
await p.setViewport({ width: 1100, height: 700, deviceScaleFactor: 2 });
await p.emulateMediaFeatures([{ name: 'prefers-color-scheme', value: 'light' }, { name: 'prefers-reduced-motion', value: 'reduce' }]);
await p.goto('file://' + page_);
await new Promise(r => setTimeout(r, 400));
await p.addStyleTag({ content: `
  body > *:not(main), main > *:not(#stage), header, footer { display: none !important; }
  #stage { height: auto !important; } #dev { transform: none !important; margin: 0 !important; }
  .off, #screen, .key .cap { visibility: hidden !important; }
  .model { top: 16px !important; }
  .knob i { display: none !important; } .knob:focus-visible, .btn:focus-visible { box-shadow: none !important; }
  * { transition: none !important; animation: none !important; caret-color: transparent !important; }` });
await p.evaluate(() => document.activeElement?.blur());
const dev = await p.$('#dev');
const states = { base: [], down: ['down'], lit: ['lit'], dim: ['dim'], downlit: ['down', 'lit'], downdim: ['down', 'dim'] };
for (const [name, cls] of Object.entries(states)) {
  await p.evaluate(cls => document.querySelectorAll('#dev .btn, #dev .key').forEach(e => { e.classList.remove('down', 'lit', 'dim'); e.classList.add(...cls); }), cls);
  await new Promise(r => setTimeout(r, 100));
  await dev.screenshot({ path: out + name + '.png', omitBackground: true });
}
await b.close();
console.log('plugin/art: ' + Object.keys(states).map(s => s + '.png').join(' '));
