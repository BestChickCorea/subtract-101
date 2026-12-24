// SPDX-License-Identifier: MPL-2.0
// Every tool, over the real protocol, against the firmware itself:  node test_mcp.mjs [app.wasm] [-v]
import { spawn } from 'node:child_process';
import { createInterface } from 'node:readline';
const here = new URL('.', import.meta.url).pathname, wasm = process.argv.slice(2).find(x => x[0] !== '-') || here + '../../app/build/emu/app.wasm';
const p = spawn(process.execPath, [here + 'server.mjs', '--sim', wasm], { stdio: ['pipe', 'pipe', 'inherit'] });
const wait = new Map(); let id = 0, ok = 0, bad = 0;
createInterface({ input: p.stdout }).on('line', s => { const m = JSON.parse(s); wait.get(m.id)?.(m); });
const rpc = (method, params) => new Promise(r => { const i = ++id; wait.set(i, r); p.stdin.write(JSON.stringify({ jsonrpc: '2.0', id: i, method, params }) + '\n'); });
const used = new Set();
async function tool(name, args, want, fails = false) {
  used.add(name);
  const r = (await rpc('tools/call', { name, arguments: args })).result, t = r.content[0].text, good = !!r.isError === fails && want.test(t);
  good ? ok++ : (bad++, console.log(`FAIL ${name} ${JSON.stringify(args)}\n  ${t}\n  not ${want}`));
  if (process.argv.includes('-v')) console.log(`> ${name} ${JSON.stringify(args)}\n${t}\n`);
  return t;
}
const init = await rpc('initialize', { protocolVersion: '2025-06-18', capabilities: {}, clientInfo: { name: 'test', version: '1' } });
init.result.serverInfo.name === 'subtract-101' ? ok++ : bad++;
const { tools } = (await rpc('tools/list')).result;
await tool('fm1_status', {}, /Patch: F01 INIT SAW\.[^]*Page: Home/);
await tool('read_screen', {}, /^HOME\. K1 OSC MIX/);
await tool('list_parameters', { search: 'cutoff' }, /filter\.cutoff \(CUTOFF\): 20 Hz to 20\.0 kHz, 0\.\.127; now 20\.0 kHz/);
await tool('list_parameters', { search: 'zebra' }, /Groups:/, true);
await tool('describe_sound', {}, /osc\.wave2 = SAW \(2\)/);
await tool('set_parameters', { changes: [{ name: 'filter.cutoff', value: '650 Hz' }, { name: 'osc.wave2', value: 'square' }, { name: 'osc.semitone', value: 7 }] }, /filter\.cutoff -> 6\d\d Hz\nosc\.wave2 -> SQUARE\nosc\.semitone -> \+7 st/);
await tool('set_parameters', { changes: [{ name: 'osc.wave2', value: 'banjo' }] }, /not one of its values/, true);
await tool('fm1_status', {}, /EDITED/);
await tool('play_notes', { notes: [60, 64, 67], seconds: 0.5 }, /Measured: -\d+(\.\d)? dB RMS/);
await tool('press_button', { button: 'EDIT' }, /Page: Oscillators/);
await tool('turn_knob', { knob: 'K3', clicks: 2 }, /K3 turned 2/);
await tool('press_button', { button: 'GLO', with: 'SEL' }, /the settings open/);
await tool('press_button', { button: 'HOME' }, /Page: Home/);
await tool('list_patches', {}, /F64 ALARM\nU01 INIT SAW/);
await tool('load_patch', { slot: 'F12' }, /Loaded F12 FM EP BELL/);
await tool('load_patch', { slot: 'X9' }, /no slot/, true);
await tool('save_patch', { slot: 'F01' }, /can't be saved over/, true);
await tool('save_patch', { slot: 'U05', name: 'qa test' }, /Saved as U05 QA TEST \(U05 INIT SAW was there\)/);
await tool('panic', {}, /All notes off/);
await tool('qa_pages', {}, /15 button presses[^]*each opened the page it should/);
await tool('qa_controls', {}, /53 controls[^]*every one took its value/);
await tool('qa_patches', { seconds: 0.3 }, /64 factory patches[^]*median -\d[^]*None silent, none clipping/);
await tool('qa_report', {}, /## Pages[^]*## Controls[^]*## Factory patches/);
const missing = tools.map(t => t.name).filter(n => !used.has(n));
if (missing.length) { bad++; console.log(`FAIL not tested: ${missing.join(', ')}`); }
p.stdin.end();
console.log(bad ? `mcp: ${bad} failed, ${ok} passed` : `mcp: all ${ok} checks passed (${tools.length} tools)`);
process.exit(bad ? 1 : 0);
