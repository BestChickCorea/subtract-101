<!-- The top of each release's notes (.github/workflows/release.yml). Update it before each tag: what changed, what
     was tested on a real FM-1, what was not, and what happens to saved patches and settings. GitHub's list of changes
     follows. Written for v0.1.9-beta. -->

**Try it first in the browser, no FM-1 needed:** https://bestchickcorea.github.io/subtract-101/emu/ ·
**Install:** https://bestchickcorea.github.io/subtract-101/install/ (back up your FM-1 first) ·
**Guide:** https://bestchickcorea.github.io/subtract-101/manual/

### What's new since v0.1-beta7 (v0.1.8-beta has the same firmware as v0.1-beta7)

- **Controls from a computer.** The install page has a new **Controls** tab: every control of the patch and the
  rhythm generator, live over USB. Move a slider and you hear it at once; turn a knob on the FM-1 and the page
  follows. Load any patch, save to a U slot, and read the screen in words.
- **Learning and checking with Claude.** `Subtract-101.mcpb` lets Claude, in the Claude desktop app, follow you
  through the Learning Hub (the lesson in plain words, what to listen for, a hint when a step won't go on, synth words
  explained) and check the FM-1 over the same connection: every page, control, factory patch and lesson.
- **Six Voices works with a MIDI keyboard.** Chapter 11's first step counted only the FM-1's own keys; a seventh note
  from a MIDI keyboard or a computer now counts too.
- **A new look for the web pages.** The installer, guide, emulator and website share Subtract 101's own colours: a lab
  notebook by day, an oscilloscope by night.
- **Built with the open compiler.** The firmware is now built with Julius Vitkauskas's open pi32v2 LLVM
  (23.1.8-5) instead of JieLi's compiler. The sound and features are the same.
- **Smoother saving.** Settings and lesson progress are written only once nothing is playing, so a save never
  interrupts the sound. SAVE still stores a patch straight away.
- **More readable themes.** Gruvbox, Nord and Solarized each have one text colour made lighter, so all text in all
  six themes reaches 4.5:1 contrast (the WCAG AA standard).
- **A screen fix.** A long OSC 1 wave value with a lesson target no longer runs into the OSC 2 label.
- **Newer installers see this as an update.** Versions now have three numbers (0.1.9). Every beta
  before v0.1.8-beta was numbered 0.1 inside the firmware, so installers could not tell them apart.

### Files

- `subtract-101-0.1.9-beta.fwsc`: the firmware, for the installer page or M-Flasher.
- `subtract-101-0.1.9-beta-slowscreen.fwsc`: the same firmware, with the newer FM-1s' screen (the FM-1 / M-VAVE logo
  under it) run at M-VAVE's own slower clock. Use it only if the screen shows noise or flickers with the usual package.
- `Subtract-101.mcpb`: Subtract 101 for the Claude desktop app (lesson help and checks). Double-click it and choose Install.
- `Subtract-101-Plugin-macOS.zip` (VST3 and AU), `Subtract-101-Plugin-Windows.zip` and `Subtract-101-Plugin-Linux.zip`
  (VST3): Subtract 101 in a DAW, the same firmware with the FM-1 as its window; no FM-1 needed. Added a few minutes
  after the release is published, once they are built and checked (pluginval, and auval for the AU). Each zip's
  *READ ME FIRST* says where to put it; the macOS plugin isn't notarized, so macOS asks first (see the guide's
  *In your DAW*).
- `licences.zip`: the licences (Subtract 101, fm1-base and felucca-bsp: MPL-2.0; the three AC79 SDK files in the
  package: Apache-2.0). `compiler.txt`: the source commit and the compiler that built it. `SHA256SUMS`: each file's
  hash. Every package is built and attested on GitHub from this tag's source.

### Tested on an FM-1

- Unit: a newer FM-1 (UC25HQ80 flash, `B36014`) with the newer screen.
- The test build from commit `05d7f04` (before the Controls tab and the Claude tool), installed over v0.1.8-beta with
  the installer page.
- Starts and restarts; every key and knob; the rhythm generator plays.
- A saved patch is kept through a power cycle; so is a finished lesson chapter.
- The rescue key: REC at power-on opens update mode.
- Checked over USB with the Claude tool, on the test build from commit `ceb4d64` (this release's firmware but for
  the Six Voices fix):
  - every page button (15 presses) opens the page it should, and each page reads aloud;
  - all 53 controls take their lowest, highest and middle values and stop at both ends;
  - all 64 factory patches load, none showing EDITED.
- And on the test build from commit `b436aa6` (this release's firmware): the whole Learning Hub, 15 chapters and 78
  steps, each done as a learner would (targets, buttons, keys, the five challenges scored), every one going on by
  itself.

### Not tested on an FM-1

- The installer's Controls tab with a real FM-1 (it was tested against the same firmware running in the emulator;
  the Claude tool, which uses the same messages, worked on the FM-1).
- Going back to stock V15 from this build.
- An FM-1 with the earlier flash (Puya, `856014`) or the earlier screen.
- The slow-screen package (no unit here shows screen noise).

### Your saved patches and settings

- Kept. Your patches (U01–U64), settings and lesson progress stay through the update; backups from earlier betas
  restore as before.
- The Gruvbox, Nord and Solarized themes look slightly different (one lighter text colour each).
