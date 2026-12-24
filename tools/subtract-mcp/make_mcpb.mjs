// SPDX-License-Identifier: MPL-2.0
// Subtract-101-QA.mcpb's folder, the Claude desktop extension, before packing (tools/build_web.sh installs its
// packages and zips it):   node make_mcpb.mjs OUT ICON.png
import { mkdirSync, copyFileSync, writeFileSync, readFileSync, rmSync } from 'node:fs';
import { execFileSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
const here = fileURLToPath(new URL('.', import.meta.url)), [out, icon] = process.argv.slice(2);
if (!out || !icon) { console.error('node make_mcpb.mjs OUT ICON.png'); process.exit(1); }
rmSync(out, { recursive: true, force: true });
const S = out + '/server/tools/subtract-mcp/', W = out + '/server/web/control/';
mkdirSync(S, { recursive: true }); mkdirSync(W, { recursive: true });
for (const f of ['server.mjs', 'package.json']) copyFileSync(here + f, S + f);
for (const f of ['s1.js', 'package.json']) copyFileSync(here + '../../web/control/' + f, W + f);
copyFileSync(icon, out + '/icon.png'); copyFileSync(here + '../../LICENSE', out + '/LICENSE');
writeFileSync(out + '/THIRD-PARTY-NOTICES.txt', `Subtract 101's MCP server (MPL-2.0, see LICENSE) carries these packages for USB MIDI, each under its own licence,
whose text is beside it in node_modules:
  @julusian/midi (MIT), with RtMidi (Copyright (c) 2003-2023 Gary P. Scavone, MIT-style)
  node-addon-api (MIT), pkg-prebuilds (MIT), tslib (0BSD)
The source: https://github.com/BestChickCorea/subtract-101 (tools/subtract-mcp).
`);
const pkg = JSON.parse(readFileSync(here + 'package.json', 'utf8'));
writeFileSync(out + '/package.json', JSON.stringify({ name: pkg.name, version: pkg.version, private: true, type: 'module', dependencies: pkg.dependencies }, null, 2) + '\n');
const tools = JSON.parse(execFileSync(process.execPath, [here + 'server.mjs', '--tools'], { encoding: 'utf8' })).map(({ name, description }) => ({ name, description }));
writeFileSync(out + '/manifest.json', JSON.stringify({
  manifest_version: '0.3', name: 'subtract-101-qa', display_name: 'Subtract 101 QA', version: pkg.version,
  description: 'Lets Claude check an M-VAVE FM-1 running Subtract 101: every control, page, button and factory patch, live over USB.',
  long_description: 'With the FM-1 plugged in over USB (running Subtract 101 0.1.9 or later), Claude can read the screen in words, set any control by name, press buttons, turn knobs, play notes, load patches, and run checks that report what passed: every page opens as it should, every control takes its whole range, every factory patch loads. A patch is only saved when you ask.\n\nOn Windows, close the installer page while Claude works with the FM-1: one program at a time can use its MIDI port.',
  author: { name: 'BestChickCorea' }, repository: { type: 'git', url: 'https://github.com/BestChickCorea/subtract-101' }, license: 'MPL-2.0', icon: 'icon.png',
  server: { type: 'node', entry_point: 'server/tools/subtract-mcp/server.mjs', mcp_config: { command: 'node', args: ['${__dirname}/server/tools/subtract-mcp/server.mjs'], env: {} } },
  tools, keywords: ['synthesizer', 'FM-1', 'MIDI', 'quality assurance', 'testing'],
  compatibility: { platforms: ['darwin', 'win32'], runtimes: { node: '>=20.0.0' } },
}, null, 2) + '\n');
console.log(`${out}: ${tools.length} tools`);
