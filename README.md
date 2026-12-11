# Subtract 101

A two-oscillator subtractive synthesizer firmware for the M-VAVE FM-1, with chorus, ping-pong delay and reverb,
and (in later phases) a built-in sound-design course. Licence to be chosen.

Design: [docs/design/](docs/design/) (master design, curriculum, patch spec, engineering notes, knowledge base).
Hardware reference: the [fm1-dev wiki](https://fm1-dev.github.io/wiki/).

Built on [fm1-base](https://github.com/charlesvestal/fm1-base) (MPL-2.0), on felucca-bsp: `base/` is a submodule.

## Layout

| Path | What |
| --- | --- |
| `app/dsp/` | The engine: portable C99, float, no allocation, no platform headers. `sub_patch.*` the 64-byte patch format, factory bank and parameter table; `sub_engine.*` voices; `sub_fx.c` chorus, delay, reverb |
| `app/app.c`, `app.h` | The firmware's app on fm1-base: controls, screen, storage |
| `app/fm1.toml` | Build settings |
| `app/tests/basic.txt` | Host simulator script: the panel driven end to end |
| `web/emulator.html` | The emulator page's template (`tools/make_emulator.py` puts the firmware inside) |
| `docs/guide.html`, `docs/img/` | The guide's source and its screenshots (`app/tests/screens.txt`) |
| `tools/build_web.sh` | The emulator and the guide as single files that open from disk, in `site/` |
| `tools/wasi/emcc` | A stand-in for Emscripten: clang + a WASI C library build fm1-base's emulator |
| `tests/web/` | The emulator's `app.wasm` headless (node), and the page in headless Chrome (puppeteer-core) |
| `tests/engine/` | Engine tests on the computer (spec values, pitch, envelopes, filter slopes, voices, loudness, WAV renders) and an instruction-count bench |

## Build and test

    git clone --recursive <this repository>
    tests/run_tests.sh                              # engine tests + host simulator (any Linux or macOS with cc)
    python3 base/tools/build.py app                 # the firmware: app/build/subtract-101.fwsc (JieLi toolchain)
    tools/build_web.sh                              # site/: the emulator and the guide, single files
    python3 base/tools/fm1_install.py app/build/subtract-101.fwsc

The emulator is the firmware's own app, compiled to WebAssembly on fm1-base's host platform: it draws the screen,
lights the panel and makes the sound exactly as the host simulator the tests run. `tools/build_web.sh` uses
Emscripten when it is installed, else `tools/wasi/emcc` (clang, wasm-ld, a WASI sysroot and compiler-rt's wasm32
builtins: on Debian/Ubuntu `apt install clang lld wasi-libc libclang-rt-18-dev-wasm32`). The page around it follows
the FM-1's layout; it needs no server.

The firmware build needs JieLi's toolchain and three AC79 SDK files: see fm1-base's README
(`base/tools/setup_toolchain.sh` pins and checks them). Back up your unit with M-Flasher before the first install.

## Status: 0.1-dev (Phases 1-3 in part)

Working, and checked on the computer:

- Engine: PolyBLEP oscillators (OSC1 morph, OSC2 five waves), Mix / Sync / X-FM / Sub modes, ZDF filter (LPF 24 / 12,
  BPF, HPF) with drive and keytrack, two ADSRs, LFO (4 waves, 3 destinations), 6 voices or mono legato, glide in
  both, chorus I/II, ping-pong delay, reverb, soft output limit. The 16 factory patches, levelled to one loudness.
- App: direct knobs and the SEL layer (hold, double-tap latch), ENV / FX / Detail Focus with the exit rules,
  A/B compare, patch browse, save to U01-U16 (kept across power-off), note latch, octave and transpose, MIDI in
  (USB, TRS) and out (USB), a scope, the load meter, screen-reader messages.

Not yet: looper, arpeggiator, GLO settings, lessons and Ear Trainer, earcons and sonification, Zoom, Low-Motion,
View B, key-LED hints. Not yet run on an FM-1.
