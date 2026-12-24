#!/usr/bin/env node
// SPDX-License-Identifier: MPL-2.0
// web/control/controls.json from the firmware itself (the emulator's app.wasm, which answers as an FM-1 does): every
// control as app/remote.h describes it, F01's values, how each value of each control reads, and the 128 slots' names.
// The installer's Controls tab shows it before an FM-1 is connected, and reads values with it.
//   node tools/make_controls.mjs app/build/emu/app.wasm            (writes web/control/controls.json)
//   node tools/make_controls.mjs app/build/emu/app.wasm --check    (fails if the file is not what the firmware says)
import { readFileSync, writeFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { simLink } from './subtract-mcp/sim.mjs';
import { S1, LIST } from '../web/control/s1.js';

const [wasm, flag] = process.argv.slice(2);
const out = fileURLToPath(new URL('../web/control/controls.json', import.meta.url));
const s1 = await new S1(simLink(wasm)).open();
const texts = {};
for (const c of s1.controls) {
  if (c.unit === LIST) continue;
  const t = [];
  for (let v = c.lo; v <= c.hi; v++) t.push(await s1.text(c, v));
  texts[c.key] = t;
}
const snap = { proto: s1.proto, version: s1.version, factory: s1.factory, controls: s1.controls, values: s1.values,
  texts, names: await s1.names() };
const json = JSON.stringify(snap) + '\n';
if (flag === '--check') {
  let had = '';
  try { had = readFileSync(out, 'utf8'); } catch (_) {}
  if (had.replace(/"version":"[^"]*"/, '') !== json.replace(/"version":"[^"]*"/, '')) {
    console.error('web/control/controls.json is not what the firmware says: run node tools/make_controls.mjs app/build/emu/app.wasm');
    process.exit(1);
  }
  console.log(`controls: web/control/controls.json matches the firmware (${s1.controls.length} controls)`);
} else {
  writeFileSync(out, json);
  console.log(`controls: ${out} (${s1.controls.length} controls, ${snap.names.length} slots, ${json.length} bytes)`);
}
process.exit(0);
