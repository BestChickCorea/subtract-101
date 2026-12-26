# Subtract 101 as a plugin (VST3, AU)

The same firmware as the FM-1 and the browser emulator, in a DAW: **VST3** for macOS, Windows and Linux, **AU** for
macOS. How to install and use it: [INSTALL.txt](INSTALL.txt) (in each zip as *READ ME FIRST*) and the guide's
*In your DAW*.

## How it is made

- **The firmware**: the emulator's `app.wasm` (fm1-base's host platform, compiled to WebAssembly), turned into C by
  WABT's `wasm2c`. Each plugin instance gets its own copy of the firmware's memory, so two on one project are two
  FM-1s. Memory is bounds-checked and the stack depth counted, so it needs no signal handlers in the host's
  process; if the firmware traps, that instance goes silent and the host carries on (`src/core.c`).
- **The plugin**: [CPLUG](https://github.com/Tremus/CPLUG)'s VST3 and AU wrappers (`src/plugin.c`). MIDI from the
  host goes to the firmware as from a keyboard on the FM-1's USB port. The firmware runs at the FM-1's 44.1 kHz; a
  windowed-sinc resampler meets the host's rate.
- **Parameters**: every control the firmware reports (`web/control/controls.json`, as the installer's Controls
  tab), under its FM-1 name and range, each value in the FM-1's words (`tools/make_plugin_params.py`). The host's
  changes go to the firmware as the computer's SET messages (`app/remote.h`); the firmware's values are read back by
  DUMP every 40 ms, so a knob turned in the window reaches the host. A parameter's id is a hash of its key, so
  automation still finds it if a later firmware adds controls. MASTER, the volume, is the plugin's own.
- **The project**: the sound as it is (every value), MASTER, and the FM-1's saved data (U slots, settings, lesson
  progress), as the firmware wrote them.
- **The window** (`src/panel.c`): drawn in software from pictures of the emulator's panel (`art/`, taken from
  `web/emulator.html` by `tools/make_plugin_art.mjs`), with the firmware's screen and lights and the knobs'
  pointers drawn on top; `src/gui_mac.m` and `src/gui_win.c` show it. Linux has no window yet.

No firmware changes: the plugin drives the same `web_*` calls as the emulator's page.

## Build

    tools/build_web.sh                   # or: PATH="$PWD/tools/wasi:$PATH" python3 base/tools/build.py app --web
    tools/make_plugin_gen.sh             # plugin/deps (CPLUG, wasm2c at pinned versions); plugin/build/gen
    plugin/tests/run.sh                  # the checks, without a host; the window's picture in plugin/build/test
    cmake -S plugin -B plugin/build/cmake -DCMAKE_BUILD_TYPE=Release && cmake --build plugin/build/cmake
                                         # plugin/build/cmake/out: Subtract 101.vst3 (+ .component on macOS)

Windows from Linux: add `-DCMAKE_TOOLCHAIN_FILE=$PWD/plugin/cmake/mingw-w64.cmake` (MinGW-w64).
When the emulator's panel changes: `tools/make_plugin_art.mjs` (see its header) for new pictures.

`.github/workflows/plugin.yml` builds all three on GitHub, checks each with pluginval (strictness 10) and the AU with
auval, and adds the zips to each release once it is published.

## Licences

Subtract 101 is MPL-2.0. In the plugin: fm1-base and felucca-bsp (MPL-2.0), CPLUG (MIT, or public domain), WABT's
wasm2c runtime (Apache-2.0), stb_image (public domain, or MIT). Each zip has them in `licences/`.
