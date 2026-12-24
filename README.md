# Subtract 101
<img width="240" height="240" alt="Home" src="https://github.com/user-attachments/assets/208570db-43d3-4b6b-a20b-9b9c57d34d76" />

**[Try it in the browser](https://bestchickcorea.github.io/subtract-101/emu/)** (no FM-1 needed, with sound) ·
**[Install](https://bestchickcorea.github.io/subtract-101/install/)** (Chrome or Edge, over USB) ·
**[Guide](https://bestchickcorea.github.io/subtract-101/manual/)** (how to use it)

A two-oscillator subtractive synthesizer firmware for the M-VAVE FM-1, made for learning and accessibility: chorus,
ping-pong delay and reverb, a Learning Hub of 15 sound-design chapters and an Ear Trainer, a live signal-chain Home
screen, a rhythm generator, six colour themes and a large-print Zoom. Unofficial: not made or endorsed by M-VAVE.

**Download:** the [releases](https://github.com/BestChickCorea/subtract-101/releases) (beta: early testing; back up
your FM-1 first, from the [Back up](https://bestchickcorea.github.io/subtract-101/backup/) page). The same installer,
emulator and guide also come as files in `site/`, to use offline.

**From a computer:** the install page's **Controls** tab shows every control live over USB, and
`Subtract-101.mcpb` (with each release) lets Claude help you through the lessons (notes, hints, words) and
check the FM-1: every page, control, factory patch and lesson
([tools/subtract-mcp](tools/subtract-mcp/README.md)). Both speak the firmware's own protocol (`app/remote.h`).

Licence: [MPL-2.0](LICENSE), as fm1-base's.

Design: [docs/design/](docs/design/) (master design, curriculum, patch spec, engineering notes, knowledge base).
Hardware reference: the [fm1-dev wiki](https://fm1-dev.github.io/wiki/).

Built on [fm1-base](https://github.com/charlesvestal/fm1-base) (MPL-2.0), on felucca-bsp: `base/` is a submodule.
<img width="2060" height="2968" alt="Subtract 101 Screens" src="https://github.com/user-attachments/assets/0958ab50-ea13-46a0-b1b5-1e15a6d5594e" />

## Layout

| Path | What |
| --- | --- |
| `app/dsp/` | The engine: portable C99, float, no allocation, no platform headers. `sub_patch.*` the 64-byte patch format, factory bank and parameter table; `sub_engine.*` voices; `sub_fx.c` chorus, delay, reverb |
| `app/app.c`, `app.h` | The firmware's app on fm1-base: controls, screen, storage |
| `app/fm1.toml` | Build settings |
| `app/tests/basic.txt`, `backup.txt` | Host simulator scripts: the panel driven end to end; backup and restore over USB |
| `app/site/landing.md` | The web site's front page |
| `tools/make_installer.py` | The installer page with the firmware inside, one file (`Subtract 101 Installer.html`), with back up and restore on the same page: `./build.sh` makes it |
| `tools/make_site.sh`, `publish_site.sh` | The web site from a release package (front page, installer, backup page, emulator, guide, package); `publish_site.sh` pushes it to a `gh-pages` branch |
| `.github/workflows/pages.yml` | The site built and deployed to GitHub Pages after each release (or by hand) |
| `.github/workflows/release.yml` | A release: built and attested on GitHub by the shared FM-1 builder when a `vX.Y` tag is pushed |
| `web/emulator.html` | The emulator page's template (`tools/make_emulator.py` puts the firmware inside) |
| `docs/guide.html`, `docs/img/` | The guide's source and its screenshots (`app/tests/screens.txt`) |
| `tools/build_web.sh` | The emulator, the guide and the installer as single files that open from disk, in `build/site/` (`OUT=site` for the committed folder) |
| `site/` | The test build: installer, emulator, guide, committed by `.github/workflows/test-build.yml` after every push |
| `.github/workflows/test-build.yml` | Builds the firmware and the pages on GitHub on every push to main, runs the tests, commits `site/` |
| `tools/wasi/emcc` | A stand-in for Emscripten: clang + a WASI C library build fm1-base's emulator |
| `tests/web/` | The emulator's `app.wasm` headless (node), and the page in headless Chrome (puppeteer-core) |
| `tests/engine/` | Engine tests on the computer (spec values, pitch, envelopes, filter slopes, voices, loudness, WAV renders) and an instruction-count bench |

## Build and test

    git clone --recursive <this repository>
    tests/run_tests.sh                              # engine tests + host simulator (any Linux or macOS with cc)
    python3 base/tools/build.py app                 # the firmware: app/build/subtract-101.fwsc (JieLi toolchain)
    tools/build_web.sh                              # build/site/: the emulator, the guide, the installer
    python3 base/tools/fm1_install.py app/build/subtract-101.fwsc

The emulator is the firmware's own app, compiled to WebAssembly on fm1-base's host platform: it draws the screen,
lights the panel and makes the sound exactly as the host simulator the tests run. `tools/build_web.sh` uses
Emscripten when it is installed, else `tools/wasi/emcc` (clang, wasm-ld, a WASI sysroot and compiler-rt's wasm32
builtins: on Debian/Ubuntu `apt install clang lld wasi-libc libclang-rt-18-dev-wasm32`). The page around it follows
the FM-1's layout; it needs no server.

## Try it: `site/`

`site/` holds what you need to try the current code, rebuilt on GitHub after every push to main
(`.github/workflows/test-build.yml`) and committed, so it always matches the code beside it:

* `Subtract 101 Installer.html`: back up and install, this build's firmware inside. Chrome or Edge, from disk.
* `Subtract 101 Emulator.html`: this build in the browser.
* `Subtract 101 Guide.html` and `READ_ME_FIRST.txt`.

Your own `./build.sh` and `tools/build_web.sh` write to `build/site/` instead (ignored by git), so `git pull` never
clashes with them.

## Release and site

The way fm1-base's firmwares do it (CTL-1, X0X, LOOM-8):

1. **Release.** `git tag v0.1 && git push origin v0.1`. `.github/workflows/release.yml` builds the package on
   GitHub with the shared FM-1 builder (`zvenson/fm1-build`, which brings the JieLi toolchain and SDK), runs
   `tests/run_tests.sh` against it, signs where it came from and publishes the release with `subtract-101-0.1.fwsc`,
   the app and the `.rfm1`. The package says `FM-1_101000100` (fm1.toml `id_prefix` + 00 01 00).
2. **Site.** When the release is published, `.github/workflows/pages.yml` builds the site from the release's own
   package (its attestation checked) and deploys it to GitHub Pages: https://bestchickcorea.github.io/subtract-101/
   with `install/` (fm1-base's Web MIDI installer, Chrome or Edge: checks the package, writes it, resumes a cut-off
   install), `backup/`, `emu/`, `manual/` and `firmware/`. It can also be run by hand from the Actions tab for any
   published release. Once: Settings > Pages > Source: GitHub Actions.
   `tools/make_site.sh 0.1 PACKAGE /tmp/site` builds the same site locally; `tools/publish_site.sh` pushes it to a
   `gh-pages` branch instead, for Pages set to deploy from a branch.

The site on GitHub Pages needs the repository public, or a plan with Pages for private repositories.

The firmware build needs JieLi's toolchain and three AC79 SDK files: see fm1-base's README
(`base/tools/setup_toolchain.sh` pins and checks them). Back up your unit with M-Flasher before the first install.

## Suupport
Subtract 100 is free and stays free: a spare-time project, made and tested by one person. If it gave your FM-1 a
second life or saved you an evening, you can buy me a coffee: [buymeacoffee.com/bestchickcorea](https://buymeacoffee.com/bestchickcorea).
It's never needed: bug reports, voices you made and word of mouth help just as much.

## Status: 0.1-beta (running on an FM-1; early testing)

Working: checked on the computer (host simulator, emulator, tests) and on an FM-1:

- Engine: PolyBLEP oscillators (OSC1 morph, OSC2 five waves), Mix / Sync / X-FM / Sub modes, ZDF filter (LPF 24 / 12,
  BPF, HPF) with drive and keytrack, two ADSRs, LFO (4 waves, 3 destinations), 6 voices or mono legato, glide in
  both, chorus I/II, ping-pong delay, reverb, soft output limit. 64 factory patches (F01–F64), levelled to one loudness.
- App: Home draws the whole synth as a live signal chain (mix, detune, cutoff, resonance on KNOB 1-4); eight more
  pages, each a curve over KNOB 1-4 (EDIT oscillators; ENV filter, filter envelope, amp envelope; LFO; FX delay and
  chorus, reverb; SEQ voice); PRESETS and ALGORITHM the two waves; a plain-language line for every control; the
  battery; six colour themes; SEL a shift for buttons (hold, double-tap latch), A/B compare (SEL + FX), patch naming,
  the rhythm generator (ARP: arpeggio, chords, euclid, turing; PLAY runs it), High-Contrast Zoom (GLO held), the spectrum, SEL reading the screen, earcons,
  sonification, Low-Motion,
  optional ear comfort and rest reminder, patch browse, save to U01-U64 (kept across power-off), SEL + SELECT to jump between the factory and user banks, note latch, octave and transpose, MIDI in
  (USB, TRS) and out (USB), a scope, the load meter, screen-reader messages.

GLO settings (MIDI channel, Local Control, Master Tune, tempo, theme, Zoom, button glow, page auto-exit, ear
comfort, rest reminder).

The Learning Hub (SEL + HOME): all 15 chapters of Curriculum v3.3, 78 steps, progress kept, taught on the same pages
you play with: each target dotted cyan on the page's curve and in cyan under its knob's value.

The Ear Trainer: three tiers in the Learning Hub, stars kept.

Not yet:
View B, key-LED hints.

On an FM-1 (2026-12-11): installs and runs; six voices of F09 with the FX at 45% of core 0; saving survives power-off.
