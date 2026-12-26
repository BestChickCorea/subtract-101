<h1 align="center">Subtract 101</h1>

<p align="center"><b>A subtractive synthesizer for the M-VAVE FM-1 that teaches sound design while you play.</b><br>
Two oscillators, a filter, two envelopes, an LFO, chorus, delay and reverb, a rhythm generator, and a Learning Hub of
15 chapters with an Ear Trainer. Made for learning and accessibility.</p>

<p align="center">
<a href="https://bestchickcorea.github.io/subtract-101/emu/"><b>Try it in your browser →</b></a> &nbsp;&nbsp;·&nbsp;&nbsp;
<a href="https://bestchickcorea.github.io/subtract-101/install/"><b>Install it on your FM-1 →</b></a> &nbsp;&nbsp;·&nbsp;&nbsp;
<a href="https://bestchickcorea.github.io/subtract-101/manual/"><b>Read the guide →</b></a> &nbsp;&nbsp;·&nbsp;&nbsp;
<a href="#in-your-daw-vst3-and-au"><b>Get the VST3 / AU plugin →</b></a>
</p>

<p align="center"><a href="https://bestchickcorea.github.io/subtract-101/emu/"><img src="docs/img/readme/emulator.png" width="760" alt="The Subtract 101 emulator: the FM-1 drawn in the browser, its screen showing Home, the whole synth as a chain of blocks from the oscillators through the filter, amp and effects"></a><br>
<sub>The real firmware, running in your browser. Click the screen, play with your computer keyboard. No FM-1 needed.</sub></p>

## Start here

<table>
<tr>
<td width="50%" valign="top">
<a href="https://bestchickcorea.github.io/subtract-101/emu/"><img src="docs/img/readme/emulator-controls.png" alt="The emulator page's Controls: the amp envelope drawn and draggable, beside a picture of the synth and the four knobs"></a>
<h3><a href="https://bestchickcorea.github.io/subtract-101/emu/">Try it in the browser</a></h3>
The same C that runs on the FM-1, with sound. Turn its knobs, or use the <b>Controls</b> under it: every control
laid out as the FM-1 has it, with what each one does.
</td>
<td width="50%" valign="top">
<a href="https://bestchickcorea.github.io/subtract-101/install/"><img src="docs/img/readme/installer.png" alt="The installer page: back up and install Subtract 101, with the firmware's version and checksum"></a>
<h3><a href="https://bestchickcorea.github.io/subtract-101/install/">Install it</a></h3>
One page in Chrome or Edge, over the USB cable: nothing else to install. It backs up your sounds first, checks the
firmware before writing it, and can put M-VAVE's stock firmware back.
</td>
</tr>
<tr>
<td width="50%" valign="top">
<a href="https://bestchickcorea.github.io/subtract-101/install/#controls"><img src="docs/img/readme/controls.png" alt="The Controls tab on one screen: the filter page with its curve, the six main controls along the top"></a>
<h3><a href="https://bestchickcorea.github.io/subtract-101/install/#controls">Shape sounds from your computer</a></h3>
The install page's <b>Controls</b> tab works a real FM-1 live over USB, on one screen: the six main controls, the
FM-1's own pages, envelopes you can drag, Undo, A/B Compare and Save.
</td>
<td width="50%" valign="top">
<a href="https://bestchickcorea.github.io/subtract-101/manual/"><img src="docs/img/readme/guide.png" alt="The guide: a quick start in seven steps, with a list of chapters"></a>
<h3><a href="https://bestchickcorea.github.io/subtract-101/manual/">Read the guide</a></h3>
A quick start in seven steps, every page and setting explained in plain words, the Learning Hub, the rhythm
generator, accessibility, and what to do if something goes wrong.
</td>
</tr>
<tr>
<td colspan="2" valign="top">
<a href="https://github.com/BestChickCorea/subtract-101/releases"><img src="docs/img/readme/plugin.png" alt="The Subtract 101 plugin's window: the FM-1 with its screen showing the delay page, a key held and the FX button lit"></a>
<h3 id="in-your-daw-vst3-and-au">In your DAW: VST3 and AU</h3>
The same firmware as a plugin: <b>VST3</b> for macOS, Windows and Linux, <b>AU</b> for macOS (Logic, GarageBand).
Its window is the FM-1; play it from your tracks, automate every control by its FM-1 name, and the project keeps
your sounds. No FM-1 needed. Download the zip for your computer from the
<a href="https://github.com/BestChickCorea/subtract-101/releases">newest release</a>
(<code>Subtract-101-Plugin-macOS.zip</code>, <code>-Windows.zip</code>, <code>-Linux.zip</code>); the
<a href="https://bestchickcorea.github.io/subtract-101/manual/#plugin">guide</a> says where to put it.
</td>
</tr>
</table>

## Learn as you play

<p align="center"><img width="760" alt="A collage of Subtract 101's screens on the FM-1" src="https://github.com/user-attachments/assets/0958ab50-ea13-46a0-b1b5-1e15a6d5594e" /></p>

- **Home draws the whole synth** as a chain, sound flowing left to right; the button under each block opens it.
  Every page says in plain words what the knob you turn does.
- **A Learning Hub** of 15 sound-design chapters that move on as you reach each step, and an **Ear Trainer** that
  deals you sounds to match by ear.
- **128 sounds**: 64 factory patches and 64 of yours, with names. A/B compare an edit with the saved sound.
- **A rhythm generator**: arpeggio, chords, euclid and turing.
- **Accessibility**: six colour themes (High Contrast too), large-print Zoom, a Low-Motion mode, earcons, the screen
  read aloud, and comfort settings for long sessions.

## Download and more

- **Releases**: [the newest package](https://github.com/BestChickCorea/subtract-101/releases). It's a beta, so back
  up your FM-1 first ([Back up page](https://bestchickcorea.github.io/subtract-101/backup/)). Unofficial: not made or endorsed by M-VAVE.
- **Offline**: the same installer, emulator and guide are single files in [`site/`](site/) that open from disk.
- **Plugin**: `Subtract-101-Plugin-macOS.zip` (VST3 and AU), `-Windows.zip` and `-Linux.zip` (VST3), with each
  release after v0.1.11-beta ([plugin/README.md](plugin/README.md)).
- **Learning with Claude**: `Subtract-101.mcpb` (with each release) lets Claude, in the Claude desktop app, help
  you through the lessons (ideas in plain words, hints, words explained) and check the FM-1: every page, control,
  factory patch and lesson ([tools/subtract-mcp](tools/subtract-mcp/README.md)). The Controls and Claude both speak
  the firmware's own protocol (`app/remote.h`).
- **Licence**: [MPL-2.0](LICENSE), as fm1-base's.
- **Design**: [docs/design/](docs/design/) (master design, curriculum, patch spec, engineering notes, knowledge base).
  Hardware reference: the [fm1-dev wiki](https://fm1-dev.github.io/wiki/).
- Built on [fm1-base](https://github.com/charlesvestal/fm1-base) (MPL-2.0), on felucca-bsp: `base/` is a submodule.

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
| `plugin/` | The VST3 and AU plugin: the emulator's firmware turned into C by wasm2c, CPLUG's wrappers, the FM-1 as its window ([plugin/README.md](plugin/README.md)); built and checked by `.github/workflows/plugin.yml` |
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
