# Subtract 101: an MCP server for quality assurance

Lets an assistant (Claude, or any app that speaks the Model Context Protocol) check an M-VAVE FM-1 running Subtract
101, live over USB: "run every check", "does every page open?", "set the cutoff to 650 Hz and read me the screen".

The FM-1 needs **Subtract 101 0.1.9 or later**.

## Set up

**Claude desktop app:** download `Subtract-101-QA.mcpb` (from the release, or the site's `claude/` folder),
double-click it and choose Install. Plug the FM-1 in, then ask "What's the FM-1 doing?"

**By hand** (Node.js 20 or later): in this folder, `npm install`, then add a stdio server that runs
`node /full/path/to/tools/subtract-mcp/server.mjs`. For Claude Code:
`claude mcp add subtract-101 -- node /full/path/to/tools/subtract-mcp/server.mjs`.

**Without an FM-1:** `node server.mjs --sim ../../app/build/emu/app.wasm` serves the firmware itself, running in the
emulator, in its place. Then the server can also measure what it plays.

On Windows only one program can use the FM-1's MIDI port: close the installer page while the assistant works.

## Tools

| Tool | |
| --- | --- |
| `fm1_status`, `read_screen` | the patch, page, lesson and voices; the screen in words |
| `list_parameters`, `describe_sound`, `set_parameters` | every control by name, its value in words; set several at once |
| `list_patches`, `load_patch`, `save_patch` | the 128 slots; saving only when asked |
| `play_notes`, `press_button`, `turn_knob`, `panic` | playing and the panel, as a finger would |
| `qa_pages` | every page button, in turn: each opens the page it should, and reads aloud |
| `qa_controls` | every control to both ends and the middle, and past them: each takes and holds its range |
| `qa_patches` | every factory patch loads; with the emulator's firmware, each one's loudness |
| `qa_report` | all three, one after another |

## How it works

The FM-1 describes its own controls (`app/remote.h`: names, ranges, choices, values, and how each value reads), so
this can't drift from the firmware. `web/control/s1.js` holds the messages; the installer page's Controls tab uses
the same file.

`node test_mcp.mjs` runs every tool against the firmware itself, built for the emulator (`tools/build_web.sh` first).
